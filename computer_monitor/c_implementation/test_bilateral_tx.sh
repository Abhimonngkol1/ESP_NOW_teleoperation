#!/bin/bash
# Quick test to verify bilateral_teleop_full_c TX is working
# Usage: sudo ./test_bilateral_tx.sh wlp1s0

INTERFACE="${1:-wlp1s0}"

echo "=========================================="
echo "  Bilateral Teleop TX Test"
echo "=========================================="
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then
    echo "❌ This script must be run as root"
    echo "   Usage: sudo $0 $INTERFACE"
    exit 1
fi

# Setup WiFi monitor mode
echo "Setting up $INTERFACE in monitor mode on channel 1..."
ifconfig $INTERFACE down
iwconfig $INTERFACE mode monitor
ifconfig $INTERFACE up
iwconfig $INTERFACE channel 1

# Verify monitor mode
MODE=$(iwconfig $INTERFACE 2>/dev/null | grep -o "Mode:[^ ]*" | cut -d: -f2)
if [ "$MODE" != "Monitor" ]; then
    echo "❌ Failed to set monitor mode"
    exit 1
fi

echo "✅ $INTERFACE is in monitor mode"
echo ""

# Check if bilateral_teleop_full_c is compiled
if [ ! -f ./bilateral_teleop_full_c ]; then
    echo "❌ bilateral_teleop_full_c not found. Compiling..."
    gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread
    if [ $? -ne 0 ]; then
        echo "❌ Compilation failed"
        exit 1
    fi
    echo "✅ Compiled successfully"
fi

echo "=========================================="
echo "  Starting bilateral_teleop_full_c"
echo "=========================================="
echo ""
echo "🔍 Watch for these indicators:"
echo "  1. '✅ TX socket created (no filter)' at startup"
echo "  2. 'TX: NNN' count increasing in status line"
echo "  3. ESP32 serial output showing 'Received ESP-NOW packet'"
echo ""
echo "Press Ctrl+C to stop after 10 seconds..."
echo ""

# Run for 10 seconds
timeout 10 ./bilateral_teleop_full_c $INTERFACE

echo ""
echo "=========================================="
echo "  Test Complete"
echo "=========================================="
echo ""
echo "✅ If you saw:"
echo "   - 'TX socket created (no filter)' → Socket creation OK"
echo "   - 'TX: 250' after 1 second → Sending 250 commands/sec"
echo "   - 'TX: 500' after 2 seconds → Consistent TX rate"
echo ""
echo "📊 Check ESP32 serial monitor for received packets"
echo ""
echo "If TX count was 0:"
echo "  - Check ESP32 MAC addresses in code (MOTOR1_MAC, MOTOR2_MAC)"
echo "  - Verify ESP32 is on same WiFi channel (channel 1)"
echo "  - Check ESP32 is running espnow_receiver or similar firmware"
