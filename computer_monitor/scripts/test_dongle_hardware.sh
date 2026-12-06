#!/bin/bash
# Hardware diagnostic for WiFi dongle monitor mode reliability
# Tests if the dongle can consistently capture packets in monitor mode

if [ "$#" -lt 1 ]; then
    echo "Usage: sudo bash test_dongle_hardware.sh <interface> [channel]"
    echo "Example: sudo bash test_dongle_hardware.sh wlp1s0 1"
    exit 1
fi

INTERFACE=$1
CHANNEL=${2:-1}
TEST_DURATION=5

echo "========================================================================"
echo "  WiFi Dongle Hardware Diagnostic"
echo "========================================================================"
echo "Interface: $INTERFACE"
echo "Channel:   $CHANNEL"
echo "Duration:  ${TEST_DURATION}s per test"
echo ""

# Color codes
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Test 1: Check if interface exists
echo "========================================================================"
echo "TEST 1: Interface Existence"
echo "------------------------------------------------------------------------"
if [ -d "/sys/class/net/$INTERFACE" ]; then
    echo -e "${GREEN}✅ Interface $INTERFACE exists${NC}"
else
    echo -e "${RED}❌ Interface $INTERFACE does NOT exist${NC}"
    echo ""
    echo "Available interfaces:"
    ls /sys/class/net/
    exit 1
fi
echo ""

# Test 2: Driver information
echo "========================================================================"
echo "TEST 2: Driver Information"
echo "------------------------------------------------------------------------"
DRIVER=$(basename $(readlink /sys/class/net/$INTERFACE/device/driver) 2>/dev/null || echo "unknown")
echo "Driver: $DRIVER"

# Get USB device info if available
if [ -d "/sys/class/net/$INTERFACE/device" ]; then
    VENDOR=$(cat /sys/class/net/$INTERFACE/device/vendor 2>/dev/null || echo "unknown")
    DEVICE=$(cat /sys/class/net/$INTERFACE/device/device 2>/dev/null || echo "unknown")
    echo "Vendor ID: $VENDOR"
    echo "Device ID: $DEVICE"
    
    # Check for known problematic drivers
    if [[ "$DRIVER" == "rtl8188eu" ]] || [[ "$DRIVER" == "r8188eu" ]]; then
        echo -e "${YELLOW}⚠️  WARNING: RTL8188EU chipset detected${NC}"
        echo "   This chipset has known monitor mode issues"
        echo "   Consider using: RTL8812AU, Atheros AR9271, or MediaTek MT7612U"
    elif [[ "$DRIVER" == "ath9k_htc" ]]; then
        echo -e "${GREEN}✅ Atheros chipset - excellent monitor mode support${NC}"
    elif [[ "$DRIVER" == "mt76" ]]; then
        echo -e "${GREEN}✅ MediaTek chipset - good monitor mode support${NC}"
    fi
fi
echo ""

# Test 3: Put interface in monitor mode
echo "========================================================================"
echo "TEST 3: Monitor Mode Setup"
echo "------------------------------------------------------------------------"
echo "Bringing interface down..."
ip link set $INTERFACE down
sleep 1

echo "Setting monitor mode..."
iw dev $INTERFACE set monitor control
if [ $? -eq 0 ]; then
    echo -e "${GREEN}✅ Monitor mode set successfully${NC}"
else
    echo -e "${RED}❌ Failed to set monitor mode${NC}"
    echo "Trying alternative method (iwconfig)..."
    iwconfig $INTERFACE mode monitor
fi

echo "Bringing interface up..."
ip link set $INTERFACE up
sleep 1

echo "Setting channel to $CHANNEL..."
iw dev $INTERFACE set channel $CHANNEL
sleep 1

# Verify
MODE=$(iw dev $INTERFACE info | grep type | awk '{print $2}')
CURR_CHAN=$(iw dev $INTERFACE info | grep channel | awk '{print $2}')
echo "Current mode: $MODE"
echo "Current channel: $CURR_CHAN"

if [ "$MODE" != "monitor" ]; then
    echo -e "${RED}❌ Interface NOT in monitor mode!${NC}"
    exit 1
else
    echo -e "${GREEN}✅ Interface in monitor mode${NC}"
fi
echo ""

# Test 4: Continuous packet capture test (5 iterations)
echo "========================================================================"
echo "TEST 4: Continuous Packet Capture Reliability Test"
echo "------------------------------------------------------------------------"
echo "This test will capture packets 5 times in a row"
echo "to check for consistency and intermittent failures"
echo ""

RESULTS=()
for i in {1..5}; do
    echo "--- Iteration $i/5 ---"
    
    # Capture for TEST_DURATION seconds
    timeout $TEST_DURATION tcpdump -i $INTERFACE -c 1000 -nn 2>/dev/null > /tmp/test_capture_$i.txt &
    TCPDUMP_PID=$!
    
    sleep $TEST_DURATION
    
    # Count packets
    PACKET_COUNT=$(wc -l < /tmp/test_capture_$i.txt 2>/dev/null || echo 0)
    
    if [ $PACKET_COUNT -gt 0 ]; then
        echo -e "${GREEN}✅ Captured $PACKET_COUNT packets${NC}"
        RESULTS+=("PASS:$PACKET_COUNT")
    else
        echo -e "${RED}❌ Captured 0 packets!${NC}"
        RESULTS+=("FAIL:0")
    fi
    
    # Brief pause between tests
    sleep 1
done
echo ""

# Analyze results
echo "========================================================================"
echo "TEST 4 RESULTS:"
echo "------------------------------------------------------------------------"
PASS_COUNT=0
FAIL_COUNT=0
TOTAL_PACKETS=0

for i in "${!RESULTS[@]}"; do
    RESULT=${RESULTS[$i]}
    STATUS=$(echo $RESULT | cut -d':' -f1)
    COUNT=$(echo $RESULT | cut -d':' -f2)
    
    echo "Iteration $((i+1)): $STATUS ($COUNT packets)"
    
    if [ "$STATUS" == "PASS" ]; then
        ((PASS_COUNT++))
        ((TOTAL_PACKETS+=COUNT))
    else
        ((FAIL_COUNT++))
    fi
done

echo ""
echo "Summary:"
echo "  Passed: $PASS_COUNT/5"
echo "  Failed: $FAIL_COUNT/5"
echo "  Total packets: $TOTAL_PACKETS"
echo ""

if [ $FAIL_COUNT -eq 0 ]; then
    echo -e "${GREEN}✅ EXCELLENT: Dongle is capturing packets consistently${NC}"
elif [ $FAIL_COUNT -le 2 ]; then
    echo -e "${YELLOW}⚠️  INTERMITTENT: Dongle has occasional capture failures${NC}"
    echo "   This suggests driver/hardware issues"
else
    echo -e "${RED}❌ POOR: Dongle failing most capture attempts${NC}"
    echo "   This dongle may not be suitable for monitor mode"
fi
echo ""

# Test 5: ESP-NOW packet test (if ESP32s are transmitting)
echo "========================================================================"
echo "TEST 5: ESP-NOW Packet Detection"
echo "------------------------------------------------------------------------"
echo "Checking for ESP-NOW packets (type 0 subtype 0xd)..."
echo "Capturing for ${TEST_DURATION}s..."
echo ""

timeout $TEST_DURATION tcpdump -i $INTERFACE -nn 'type mgt subtype action' 2>/dev/null > /tmp/test_espnow.txt

ESPNOW_COUNT=$(wc -l < /tmp/test_espnow.txt 2>/dev/null || echo 0)

if [ $ESPNOW_COUNT -gt 0 ]; then
    echo -e "${GREEN}✅ Detected $ESPNOW_COUNT ESP-NOW-like packets${NC}"
    echo ""
    echo "First few packets:"
    head -5 /tmp/test_espnow.txt
else
    echo -e "${YELLOW}⚠️  No ESP-NOW packets detected${NC}"
    echo "   This could mean:"
    echo "   1. ESP32s are not transmitting"
    echo "   2. ESP32s are on a different channel"
    echo "   3. Packet filter is too restrictive"
fi
echo ""

# Test 6: Check for packet drops in kernel
echo "========================================================================"
echo "TEST 6: Kernel Packet Statistics"
echo "------------------------------------------------------------------------"
ifconfig $INTERFACE | grep -E "(RX packets|RX errors|dropped|overruns)"
echo ""

RX_DROPPED=$(ifconfig $INTERFACE | grep dropped | awk '{print $4}' | cut -d':' -f2 | head -1)
if [ ! -z "$RX_DROPPED" ] && [ "$RX_DROPPED" -gt 0 ]; then
    echo -e "${YELLOW}⚠️  WARNING: $RX_DROPPED packets dropped at kernel level${NC}"
    echo "   This suggests the dongle/driver is overwhelmed"
else
    echo -e "${GREEN}✅ No kernel-level packet drops${NC}"
fi
echo ""

# Final recommendations
echo "========================================================================"
echo "RECOMMENDATIONS:"
echo "========================================================================"

if [ $FAIL_COUNT -gt 0 ]; then
    echo "❌ Your WiFi dongle has reliability issues in monitor mode"
    echo ""
    echo "Recommended actions:"
    echo "  1. Try a different USB port (preferably USB 2.0)"
    echo "  2. Update WiFi driver: sudo apt update && sudo apt upgrade"
    echo "  3. Reduce CPU load on the VM"
    echo "  4. Consider a better WiFi chipset:"
    echo "     • Atheros AR9271 (ath9k_htc driver) - Best"
    echo "     • Realtek RTL8812AU (rtl8812au driver) - Good"
    echo "     • MediaTek MT7612U (mt76 driver) - Good"
    echo "     • AVOID: RTL8188EU/RTL8188FU - Poor monitor mode"
    echo ""
    echo "  5. If on VMware/VirtualBox:"
    echo "     • Ensure USB 2.0/3.0 passthrough is enabled"
    echo "     • Try USB controller passthrough instead of USB device passthrough"
    echo "     • Allocate more RAM/CPU to the VM"
fi

if [ $ESPNOW_COUNT -eq 0 ]; then
    echo ""
    echo "⚠️  No ESP-NOW packets detected"
    echo ""
    echo "Next steps:"
    echo "  1. Verify ESP32s are transmitting (check serial output)"
    echo "  2. Scan for ESP32s channel: sudo python3 test_channel_scan.py $INTERFACE"
    echo "  3. Use Wireshark to see ALL packets:"
    echo "     sudo wireshark -i $INTERFACE -k"
fi

echo ""
echo "========================================================================"
echo "NEXT STEPS:"
echo "========================================================================"
echo "1. Use Wireshark for detailed packet inspection:"
echo "   sudo wireshark -i $INTERFACE -k"
echo ""
echo "2. If Wireshark shows packets but Python scripts don't:"
echo "   → Software/filter issue, not hardware"
echo ""
echo "3. If Wireshark shows NO packets:"
echo "   → Hardware/driver issue, replace dongle"
echo ""
echo "4. Run ESP-NOW diagnostic:"
echo "   sudo python3 diagnose_espnow_packets.py $INTERFACE"
echo ""

# Cleanup
rm -f /tmp/test_capture_*.txt /tmp/test_espnow.txt

echo "Diagnostic complete!"
echo ""
