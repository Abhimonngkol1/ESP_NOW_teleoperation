#!/bin/bash
# Quick test to verify bilateral_teleop_full_c can receive packets
# Usage: sudo ./quick_packet_test.sh [interface]

INTERFACE="${1:-wlp1s0}"
TEST_DURATION=10

echo "=========================================="
echo " Quick Packet Reception Test"
echo "=========================================="
echo "Interface: $INTERFACE"
echo "Duration: $TEST_DURATION seconds"
echo ""

# Check root
if [ "$EUID" -ne 0 ]; then 
    echo "❌ ERROR: Must run with sudo"
    exit 1
fi

# Setup WiFi monitor mode
echo "Setting up WiFi monitor mode..."
ifconfig "$INTERFACE" down
iwconfig "$INTERFACE" mode monitor
ifconfig "$INTERFACE" up
iwconfig "$INTERFACE" channel 1

sleep 1

# Verify
MODE=$(iwconfig "$INTERFACE" 2>/dev/null | grep -oP "Mode:\K\w+")
CHAN=$(iwconfig "$INTERFACE" 2>/dev/null | grep -oP "Frequency:[^C]+\(Channel \K\d+")

if [ "$MODE" = "Monitor" ] && [ "$CHAN" = "1" ]; then
    echo "✅ WiFi configured: Monitor mode, Channel 1"
else
    echo "❌ ERROR: WiFi configuration failed"
    exit 1
fi

echo ""
echo "Running bilateral_teleop_full_c for $TEST_DURATION seconds..."
echo "Look for 'Packets RX:' lines in output below"
echo "================================================"
echo ""

timeout $TEST_DURATION ./bilateral_teleop_full_c "$INTERFACE" 2>&1 || true

echo ""
echo "================================================"
echo "Test complete!"
echo ""
echo "What to check:"
echo "  - 'Packets RX: XXX' should be > 0"
echo "  - 'Routed M1: XXX' should be > 0"
echo "  - 'Routed M2: XXX' should be > 0"
echo ""
echo "If all zeros, see PACKET_RECEPTION_DEBUG.md"
