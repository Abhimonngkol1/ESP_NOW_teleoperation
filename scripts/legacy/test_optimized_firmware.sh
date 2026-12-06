#!/bin/bash
# Test optimized ESP32 firmware based on Hackaday research

echo "════════════════════════════════════════════════════════════"
echo "  ESP32 Optimized Firmware Test"
echo "  Based on: https://hackaday.io/project/161896-linux-espnow"
echo "════════════════════════════════════════════════════════════"
echo ""
echo "✨ OPTIMIZATIONS APPLIED:"
echo "  ✅ AMPDU disabled (immediate packet transmission)"
echo "  ✅ Fixed WiFi rate @ 54Mbps (no adaptive negotiation)"
echo "  ✅ Proper WiFi init sequence (stop/deinit/reconfig)"
echo "  ✅ Motor ID filtering (broadcast command handling)"
echo "  ✅ TDMA timing (Motor 2 offset by 25ms)"
echo ""
echo "📊 EXPECTED IMPROVEMENTS:"
echo "  • Packet loss: 74% → <10%"
echo "  • RTT: 24ms → <10ms"
echo "  • RX frequency: 500Hz stable (both motors)"
echo ""

cd /mnt/hgfs/bilateral_teleop/esp_firmware

# Check platformio
if ! command -v pio &> /dev/null; then
    echo "❌ PlatformIO not found! Install: pip install platformio"
    exit 1
fi

# Function to update main.cpp and flash
flash_optimized() {
    local motor_id=$1
    local port=$2
    local src_file=$3
    
    echo "════════════════════════════════════════════════════════════"
    echo "  Flashing Motor $motor_id (Optimized)"
    echo "════════════════════════════════════════════════════════════"
    
    if [ ! -e "$port" ]; then
        echo "⚠️  Warning: Port $port not found!"
        read -p "   Skip? (y/n) " -n 1 -r
        echo
        if [[ $REPLY =~ ^[Yy]$ ]]; then
            return
        fi
    fi
    
    # Backup current main.cpp
    if [ -f "src/main.cpp" ]; then
        cp src/main.cpp src/main.cpp.backup
    fi
    
    # Copy optimized source as main.cpp
    echo "📝 Using $src_file as main.cpp"
    cp "$src_file" src/main.cpp
    
    # Build
    echo "🔨 Building..."
    pio run -e esp32dev
    
    if [ $? -ne 0 ]; then
        echo "❌ Build failed for Motor $motor_id"
        return 1
    fi
    
    # Flash
    echo "⚡ Flashing to $port..."
    pio run -e esp32dev -t upload --upload-port $port
    
    if [ $? -eq 0 ]; then
        echo "✅ Motor $motor_id flashed successfully!"
    else
        echo "❌ Failed to flash Motor $motor_id"
        return 1
    fi
    
    # Restore backup
    if [ -f "src/main.cpp.backup" ]; then
        mv src/main.cpp.backup src/main.cpp
    fi
    
    echo ""
}

# Check if optimized files exist
if [ ! -f "src/simulator_motor_optimized.cpp" ]; then
    echo "❌ Optimized source files not found!"
    echo "   Expected: src/simulator_motor_optimized.cpp"
    exit 1
fi

echo "Which motors to flash?"
echo "  1) Motor 1 only"
echo "  2) Motor 2 only"  
echo "  3) Both motors"
read -p "Selection (1-3): " selection

case $selection in
    1)
        read -p "Port for Motor 1 [/dev/ttyUSB0]: " port1
        port1=${port1:-/dev/ttyUSB0}
        flash_optimized 1 $port1 "src/simulator_motor_optimized.cpp"
        ;;
    2)
        read -p "Port for Motor 2 [/dev/ttyUSB1]: " port2
        port2=${port2:-/dev/ttyUSB1}
        flash_optimized 2 $port2 "src/simulator_motor2_optimized.cpp"
        ;;
    3)
        read -p "Port for Motor 1 [/dev/ttyUSB0]: " port1
        port1=${port1:-/dev/ttyUSB0}
        read -p "Port for Motor 2 [/dev/ttyUSB1]: " port2
        port2=${port2:-/dev/ttyUSB1}
        
        flash_optimized 1 $port1 "src/simulator_motor_optimized.cpp"
        sleep 2
        flash_optimized 2 $port2 "src/simulator_motor2_optimized.cpp"
        ;;
    *)
        echo "Invalid selection"
        exit 1
        ;;
esac

echo ""
echo "════════════════════════════════════════════════════════════"
echo "  Flashing Complete!"
echo "════════════════════════════════════════════════════════════"
echo ""
echo "📊 TESTING PROCEDURE:"
echo ""
echo "1. Open serial monitors for both ESP32s:"
echo "   Terminal 1: pio device monitor -p $port1 -b 115200"
echo "   Terminal 2: pio device monitor -p $port2 -b 115200"
echo ""
echo "2. Verify ESP32s boot with optimized WiFi:"
echo "   Look for:"
echo "   - 'OPTIMIZED WiFi init'"
echo "   - 'AMPDU disabled'"
echo "   - 'Fixed rate set successfully'"
echo "   - For Motor 2: 'TDMA synchronized'"
echo ""
echo "3. Run computer monitor:"
echo "   cd /mnt/hgfs/bilateral_teleop/computer_monitor"
echo "   sudo python3 monitor_with_metrics.py"
echo ""
echo "4. Check for improvements:"
echo "   ✅ Packet loss < 10% (was 74%)"
echo "   ✅ Both motors RX ~50 Hz (was 546Hz M1, 2Hz M2)"
echo "   ✅ Reception balance < 10% (was 97.4%)"
echo "   ✅ RTT < 10ms (was 24ms)"
echo "   ✅ Motors receiving commands (check serial: '✅ M1: RX #100')"
echo ""
echo "5. Serial commands available:"
echo "   w = apply positive torque"
echo "   s = apply negative torque"
echo "   x = stop"
echo "   r = reset position"
echo "   m = print metrics"
echo "   i = show MAC address"
echo "   b = reboot ESP32"
echo ""
echo "════════════════════════════════════════════════════════════"
echo ""
