#!/bin/bash
# Flash updated firmware to both ESP32s with motor_id filtering

echo "=================================================="
echo "  ESP32 Firmware Update - Motor Command Fix"
echo "=================================================="
echo ""
echo "Changes:"
echo "  ✅ Added motor_id filtering in ComputerCommand"
echo "  ✅ ESP32s now only process commands for their ID"
echo "  ✅ Reduced control loop to 50Hz"
echo ""

# Check if platformio is available
if ! command -v pio &> /dev/null; then
    echo "❌ PlatformIO not found! Install with: pip install platformio"
    exit 1
fi

cd /mnt/hgfs/bilateral_teleop/esp_firmware

echo "🔨 Building firmware..."
pio run -e esp32dev

if [ $? -ne 0 ]; then
    echo "❌ Build failed!"
    exit 1
fi

echo ""
echo "✅ Build successful!"
echo ""

# Function to flash a specific motor
flash_motor() {
    local motor_id=$1
    local port=$2
    
    echo "=================================================="
    echo "  Flashing Motor $motor_id (Port: $port)"
    echo "=================================================="
    
    if [ ! -e "$port" ]; then
        echo "⚠️  Warning: Port $port not found!"
        read -p "   Continue anyway? (y/n) " -n 1 -r
        echo
        if [[ ! $REPLY =~ ^[Yy]$ ]]; then
            echo "   Skipping Motor $motor_id"
            return
        fi
    fi
    
    # Update MOTOR_ID in code before flashing
    if [ "$motor_id" == "1" ]; then
        echo "📝 Setting MOTOR_ID=1 in simulator_motor.cpp"
        sed -i 's/#define MOTOR_ID.*/#define MOTOR_ID 1/' src/simulator_motor.cpp
        pio run -e esp32dev -t upload --upload-port $port
    else
        echo "📝 Setting MOTOR_ID=2 in simulator_motor2.cpp"  
        sed -i 's/#define MOTOR_ID.*/#define MOTOR_ID 2/' src/simulator_motor2.cpp
        # For motor 2, we need to use simulator_motor2.cpp as main
        pio run -e esp32dev -t upload --upload-port $port
    fi
    
    if [ $? -eq 0 ]; then
        echo "✅ Motor $motor_id flashed successfully!"
    else
        echo "❌ Failed to flash Motor $motor_id"
    fi
    echo ""
}

# Flash both motors
echo "Which motors do you want to flash?"
echo "  1) Motor 1 only"
echo "  2) Motor 2 only"
echo "  3) Both motors"
read -p "Selection (1-3): " selection

case $selection in
    1)
        read -p "Enter port for Motor 1 (e.g., /dev/ttyUSB0): " port1
        flash_motor 1 $port1
        ;;
    2)
        read -p "Enter port for Motor 2 (e.g., /dev/ttyUSB1): " port2
        flash_motor 2 $port2
        ;;
    3)
        read -p "Enter port for Motor 1 (e.g., /dev/ttyUSB0): " port1
        read -p "Enter port for Motor 2 (e.g., /dev/ttyUSB1): " port2
        flash_motor 1 $port1
        flash_motor 2 $port2
        ;;
    *)
        echo "Invalid selection"
        exit 1
        ;;
esac

echo ""
echo "=================================================="
echo "  Flashing Complete!"
echo "=================================================="
echo ""
echo "Next steps:"
echo "  1. Open serial monitors to verify ESP32s boot correctly"
echo "  2. Run: cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo python3 monitor_with_metrics.py"
echo "  3. Check for '✅ RX cmd for M1' messages in serial output"
echo "  4. Verify packet loss drops below 10%"
echo ""
