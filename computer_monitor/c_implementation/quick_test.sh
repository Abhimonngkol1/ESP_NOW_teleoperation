#!/bin/bash
# Quick test: Can we receive packets? Can ESP32 receive our broadcast?

echo "=== Quick ESP-NOW Test ==="
echo ""
echo "Step 1: Testing RX (listening for 3 seconds)"
echo "You should see ESP32 packets if it's transmitting..."
echo ""

timeout 3s sudo ./espnow_receiver wlp1s0 2>/dev/null | head -20

echo ""
echo "Step 2: Testing TX (sending broadcast)"
echo "Sending 5 broadcast packets..."
echo ""

for i in {1..5}; do
    sudo ./test_espnow_tx wlp1s0 FF:FF:FF:FF:FF:FF 2>&1 | grep "Sent"
    sleep 0.2
done

echo ""
echo "=== Results ==="
echo "If Step 1 showed packets: ✓ RX works"
echo "If Step 2 sent successfully: ✓ TX sent (check ESP32 serial)"
echo ""
echo "To verify ESP32 received:"
echo "1. Flash espnow_echo_test.cpp to ESP32"
echo "2. Monitor serial: pio device monitor"
echo "3. Run this test again"
