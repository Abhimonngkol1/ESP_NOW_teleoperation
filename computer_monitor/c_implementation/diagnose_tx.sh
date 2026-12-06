#!/bin/bash
# Comprehensive diagnostic for ESP-NOW TX issues

echo "=== ESP-NOW TX Diagnostic ==="
echo ""

INTERFACE="${1:-wlp1s0}"

echo "1. WiFi Interface Check"
echo "   Interface: $INTERFACE"
MODE=$(iwconfig "$INTERFACE" 2>&1 | grep "Mode:" | awk -F: '{print $2}' | awk '{print $1}')
CHANNEL=$(iwconfig "$INTERFACE" 2>&1 | grep "Frequency" | grep -oP 'Channel \K[0-9]+')
echo "   Mode: $MODE"
echo "   Channel: $CHANNEL"
if [ "$MODE" != "Monitor" ]; then
    echo "   ❌ NOT in monitor mode!"
    exit 1
fi
echo "   ✅ Monitor mode OK"
echo ""

echo "2. Can we receive ESP-NOW packets?"
echo "   Testing for 2 seconds..."
RECV_TEST=$(timeout 2s sudo ./espnow_receiver "$INTERFACE" 2>/dev/null | grep -c "Motor")
if [ "$RECV_TEST" -gt 0 ]; then
    echo "   ✅ Receiving $RECV_TEST packets from ESP32"
else
    echo "   ❌ NOT receiving any packets from ESP32"
    echo "      → ESP32 may not be transmitting"
    echo "      → Channel mismatch?"
fi
echo ""

echo "3. TX Test Results"
echo "   Testing 3 different packet formats..."
echo ""

echo "   a) Linux-ESPNOW exact format:"
sudo ./test_working_format "$INTERFACE" 2>&1 | grep "Sent"

echo ""
echo "   b) Our custom format:"
sudo ./test_espnow_tx "$INTERFACE" FF:FF:FF:FF:FF:FF 2>&1 | grep "Sent"

echo ""
echo "   c) Python/Scapy format:"
sudo python3 test_python_tx.py "$INTERFACE" 2>&1 | grep -E "Sent|sent"

echo ""
echo "=== Summary ==="
echo ""
echo "If ALL TX tests say 'Sent' successfully:"
echo "  → Packets ARE being transmitted from PC"
echo "  → Problem is ESP32 NOT RECEIVING"
echo ""
echo "Likely causes:"
echo "  1. ESP32 not on channel $CHANNEL"
echo "  2. ESP32 ESP-NOW not initialized"
echo "  3. ESP32 not configured to accept broadcast"
echo "  4. ESP32 WiFi powered down / in wrong mode"
echo ""
echo "Next steps:"
echo "  1. Flash espnow_echo_test.cpp to ESP32"
echo "  2. Check ESP32 serial output shows:"
echo "     - ESP-NOW initialized"
echo "     - WiFi channel = $CHANNEL"
echo "     - Waiting for packets"
echo "  3. Run this diagnostic again"
echo "  4. Check ESP32 serial for 'PACKET RECEIVED' message"
