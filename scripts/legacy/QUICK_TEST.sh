#!/bin/bash
# QUICK TEST - Run this to test the fixes

echo "🚀 QUICK TEST: Original Firmware + Computer Fixes"
echo ""
echo "Prerequisites:"
echo "  • ESP32s already flashed with simulator_motor.cpp and simulator_motor2.cpp"
echo "  • WiFi adapter in monitor mode (run prep.sh if not)"
echo ""
read -p "Continue? (y/n) " -n 1 -r
echo
if [[ ! $REPLY =~ ^[Yy]$ ]]; then
    exit 0
fi

cd /mnt/hgfs/bilateral_teleop/computer_monitor

echo ""
echo "Starting monitor with:"
echo "  • Control loop: 50Hz (was 100Hz)"
echo "  • Command format: Includes motor_id"
echo "  • Expected: <30% packet loss (was 74%)"
echo ""
echo "Watch for:"
echo "  ✅ 'Motor1 TX' and 'Motor2 TX' counts increasing"
echo "  ✅ 'Packet Loss < 30%'"
echo "  ✅ 'Reception Balance' improving"
echo ""
echo "Press Ctrl+C to stop"
echo ""
sleep 3

sudo python3 monitor_with_metrics.py
