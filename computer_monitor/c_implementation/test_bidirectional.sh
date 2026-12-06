#!/bin/bash
# Test ESP-NOW packet transmission from Linux to ESP32
# This script demonstrates bidirectional ESP-NOW communication

set -e

INTERFACE="${1:-wlp1s0}"
ESP32_MAC="${2:-A8:42:E3:CA:2D:E4}"  # Default to Motor 1 MAC

echo "======================================"
echo "ESP-NOW TX/RX Test"
echo "======================================"
echo "Interface: $INTERFACE"
echo "Target ESP32 MAC: $ESP32_MAC"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then
    echo "Error: Must run as root (use sudo)"
    exit 1
fi

# Check if interface exists
if ! ip link show "$INTERFACE" > /dev/null 2>&1; then
    echo "Error: Interface $INTERFACE not found"
    exit 1
fi

# Check if in monitor mode
MODE=$(iwconfig "$INTERFACE" 2>&1 | grep "Mode:" | awk '{print $1}' | cut -d: -f2)
if [ "$MODE" != "Monitor" ]; then
    echo "⚠ Interface not in monitor mode"
    echo "Run: sudo ./prep.sh $INTERFACE"
    exit 1
fi

echo "✓ Interface is in monitor mode"
echo ""

# Compile if needed
if [ ! -f test_espnow_tx ]; then
    echo "Compiling test_espnow_tx..."
    gcc -o test_espnow_tx test_espnow_tx.c -O2 -Wall
    echo "✓ Compiled"
fi

echo "======================================"
echo "Step 1: Test Packet Reception"
echo "======================================"
echo "Starting receiver for 5 seconds..."
echo "Make sure ESP32 is sending packets!"
echo ""

timeout 5s ./espnow_receiver "$INTERFACE" || true

echo ""
echo "======================================"
echo "Step 2: Test Packet Transmission"
echo "======================================"
echo "Sending test command to ESP32..."
echo ""

./test_espnow_tx "$INTERFACE" "$ESP32_MAC"

echo ""
echo "======================================"
echo "Step 3: Monitor Response"
echo "======================================"
echo "Listening for ESP32 response (5 seconds)..."
echo ""

timeout 5s ./espnow_receiver "$INTERFACE" || true

echo ""
echo "======================================"
echo "Test Complete"
echo "======================================"
echo ""
echo "If you saw packets in Step 1 and Step 3:"
echo "  ✓ Bidirectional communication is working!"
echo ""
echo "If you only saw packets in Step 1:"
echo "  ✗ ESP32 is not receiving your commands"
echo "  → Check WiFi channel match"
echo "  → Check ESP32 MAC address"
echo "  → Verify ESP32 is configured to receive from your PC MAC"
echo ""
echo "If you saw no packets at all:"
echo "  ✗ Reception is not working"
echo "  → Check monitor mode setup"
echo "  → Check ESP32 is powered and running"
echo "  → Check WiFi channel"
