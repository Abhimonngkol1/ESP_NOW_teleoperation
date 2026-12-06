#!/bin/bash
# Script to flash the struct debug test firmware to ESP32

echo "=========================================="
echo "ESP32 Struct Debug Test Firmware Flasher"
echo "=========================================="
echo ""

cd /mnt/hgfs/bilateral_teleop/esp_firmware

echo "Building test firmware..."
pio run

if [ $? -eq 0 ]; then
    echo ""
    echo "✅ Build successful!"
    echo ""
    echo "=========================================="
    echo "Ready to flash to ESP32"
    echo "=========================================="
    echo ""
    echo "IMPORTANT: Make sure only ONE ESP32 is connected!"
    echo ""
    echo "Press Enter to flash, or Ctrl+C to cancel..."
    read
    
    echo ""
    echo "Flashing firmware..."
    pio run --target upload
    
    if [ $? -eq 0 ]; then
        echo ""
        echo "✅ Flash successful!"
        echo ""
        echo "Opening serial monitor..."
        echo "Press Ctrl+C to exit monitor"
        sleep 2
        pio device monitor
    else
        echo ""
        echo "❌ Flash failed!"
        exit 1
    fi
else
    echo ""
    echo "❌ Build failed!"
    exit 1
fi
