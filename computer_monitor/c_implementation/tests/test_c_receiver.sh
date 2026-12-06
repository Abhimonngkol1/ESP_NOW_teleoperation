#!/bin/bash
# Quick test script for C receiver

echo "=========================================="
echo "Testing C-based ESP-NOW Receiver"
echo "=========================================="
echo ""

INTERFACE=${1:-wlp1s0}
CHANNEL=${2:-1}

echo ""
echo "Step 2: Checking interface status..."
iwconfig $INTERFACE | grep -E "Mode|Channel"

echo ""
echo "Step 3: Starting C receiver (will run for 10 seconds)..."
echo "        Press Ctrl+C to stop earlier"
echo ""

# Run receiver with timeout
timeout 10 sudo ./espnow_receiver wlp1s0 

echo ""
echo "=========================================="
echo "Test complete!"
echo "=========================================="
echo ""
echo "What to check:"
echo "  • Did you see 'Waiting for ESP-NOW packets...'? → Receiver started OK"
echo "  • Did you see packet counts? → Receiving packets! ✓"
echo "  • Did you see '0 packets'? → No packets received (check ESP32s)"
echo ""
echo "Next steps:"
echo "  • If receiving packets: Success! C receiver works"
echo "  • If not receiving: Compare with Python version"
echo "    sudo python3 diagnose_espnow_packets.py $INTERFACE"
