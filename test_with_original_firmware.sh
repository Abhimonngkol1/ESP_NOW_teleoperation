#!/bin/bash
# Test with ORIGINAL simulator firmware + Computer-side optimizations

echo "════════════════════════════════════════════════════════════"
echo "  Testing Original Firmware + Computer Optimizations"
echo "════════════════════════════════════════════════════════════"
echo ""
echo "✅ COMPUTER-SIDE FIXES ALREADY APPLIED:"
echo "   • Control loop: 100Hz → 50Hz (reduces TX from 200 to 100 pkt/s)"
echo "   • Command packets now include motor_id for filtering"
echo "   • Total network load: 240 pkt/s → 140 pkt/s"
echo ""
echo "📝 USING ORIGINAL ESP32 FIRMWARE:"
echo "   • simulator_motor.cpp (Motor 1)"
echo "   • simulator_motor2.cpp (Motor 2)"
echo "   • Already optimized for Arduino framework"
echo "   • 54Mbps data rate, broadcast mode, proper alignment"
echo ""
echo "🎯 EXPECTED IMPROVEMENTS:"
echo "   • Packet loss: 74% → <30%"
echo "   • Motors receive commands consistently"
echo "   • Reception balance improves"
echo ""

cd /mnt/hgfs/bilateral_teleop

echo "════════════════════════════════════════════════════════════"
echo "Step 1: Verify computer-side fixes"
echo "════════════════════════════════════════════════════════════"
echo ""
echo "Checking monitor_with_metrics.py..."
if grep -q "time.sleep(0.02)" computer_monitor/monitor_with_metrics.py; then
    echo "✅ Control loop set to 50Hz (0.02s sleep)"
else
    echo "❌ Control loop NOT set to 50Hz!"
    echo "   Run: Fix applied earlier should be present"
fi

if grep -q "STRUCT_FORMAT_TX = '<Bxfffff'" computer_monitor/monitor_with_metrics.py; then
    echo "✅ TX format includes motor_id"
else
    echo "❌ TX format missing motor_id!"
fi
echo ""

echo "════════════════════════════════════════════════════════════"
echo "Step 2: Check ESP32 firmware"
echo "════════════════════════════════════════════════════════════"
cd esp_firmware

# Check which firmware is active
ACTIVE_FW=$(grep "^[[:space:]]*+" platformio.ini | grep -v "^[[:space:]]*;" | tail -1)
echo "Currently selected: $ACTIVE_FW"
echo ""

echo "Recommended firmware per motor:"
echo "  Motor 1: +<simulator_motor.cpp>"
echo "  Motor 2: +<simulator_motor2.cpp>"
echo ""

read -p "Flash firmware now? (y/n) " -n 1 -r
echo
if [[ ! $REPLY =~ ^[Yy]$ ]]; then
    echo "Skipping firmware flash"
    echo ""
    echo "To flash manually:"
    echo "  1. Edit platformio.ini, set build_src_filter"
    echo "  2. pio run -e esp32dev -t upload --upload-port /dev/ttyUSBx"
    exit 0
fi

echo ""
read -p "Port for Motor 1 [/dev/ttyUSB0]: " port1
port1=${port1:-/dev/ttyUSB0}
read -p "Port for Motor 2 [/dev/ttyUSB1]: " port2
port2=${port2:-/dev/ttyUSB1}

# Flash Motor 1
echo ""
echo "Flashing Motor 1..."
# Update platformio.ini for Motor 1
sed -i 's/^[[:space:]]*+<simulator_motor[^>]*\.cpp>/    +<simulator_motor.cpp>/' platformio.ini
sed -i 's/^[[:space:]]*+<simulator_motor2\.cpp>/    ; +<simulator_motor2.cpp>/' platformio.ini
pio run -e esp32dev -t upload --upload-port $port1

if [ $? -eq 0 ]; then
    echo "✅ Motor 1 flashed"
else
    echo "❌ Motor 1 flash failed"
fi

# Flash Motor 2  
echo ""
echo "Flashing Motor 2..."
sed -i 's/^[[:space:]]*+<simulator_motor\.cpp>/    ; +<simulator_motor.cpp>/' platformio.ini
sed -i 's/^[[:space:]]*; *+<simulator_motor2\.cpp>/    +<simulator_motor2.cpp>/' platformio.ini
pio run -e esp32dev -t upload --upload-port $port2

if [ $? -eq 0 ]; then
    echo "✅ Motor 2 flashed"
else
    echo "❌ Motor 2 flash failed"
fi

echo ""
echo "════════════════════════════════════════════════════════════"
echo "Step 3: Test the system"
echo "════════════════════════════════════════════════════════════"
echo ""
echo "1. Open serial monitors (optional, for debugging):"
echo "   pio device monitor -p $port1 -b 115200"
echo "   pio device monitor -p $port2 -b 115200"
echo ""
echo "2. Run computer monitor:"
echo "   cd /mnt/hgfs/bilateral_teleop/computer_monitor"
echo "   sudo python3 monitor_with_metrics.py"
echo ""
echo "3. Check metrics after 60 seconds:"
echo "   ✅ Packet loss < 30% (was 74%)"
echo "   ✅ Motor1 RX and Motor2 RX both > 0"
echo "   ✅ Motors receiving commands (TX count increasing)"
echo "   ✅ Reception balance < 50% (was 97.4%)"
echo ""
echo "4. If packet loss still >20%, next steps:"
echo "   • Add TDMA to Motor 2 (25ms offset)"
echo "   • Reduce print frequency in Python"
echo "   • Check WiFi interference"
echo ""
echo "════════════════════════════════════════════════════════════"
