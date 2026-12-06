
#!/bin/bash
# Fix WiFi interface for ESP-NOW reception
# This script addresses common issues that can cause packet reception to fail

INTERFACE="wlp1s0"

echo "========================================="
echo "WiFi Interface Fix Script"
echo "========================================="
echo ""

echo "1. Taking interface down..."
sudo ifconfig $INTERFACE down

echo "2. Setting monitor mode..."
sudo iwconfig $INTERFACE mode monitor

echo "3. Bringing interface up..."
sudo ifconfig $INTERFACE up

echo "4. Setting channel 1..."
sudo iwconfig $INTERFACE channel 1

echo "5. Attempting to disable power management..."
sudo iwconfig $INTERFACE power off 2>/dev/null || echo "   (Power management control not available)"

echo ""
echo "6. Current interface status:"
iwconfig $INTERFACE

echo ""
echo "========================================="
echo "✅ Interface configuration complete!"
echo "========================================="
echo ""
echo "Now test with: sudo ./bilateral_teleop_full_cv1 wlp1s0"
