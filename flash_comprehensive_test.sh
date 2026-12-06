#!/bin/bash

# Flash comprehensive struct debug firmware to ESP32
# This firmware sends 10 unique test packets for complete struct analysis

echo "======================================"
echo "Flash Comprehensive Struct Debug Test"
echo "======================================"
echo ""

cd /mnt/hgfs/bilateral_teleop/esp_firmware

# Check if PlatformIO is available
if ! command -v pio &> /dev/null; then
    echo "❌ PlatformIO not found!"
    echo "Install with: pip install platformio"
    exit 1
fi

echo "📝 Backing up main.cpp..."
if [ -f src/main.cpp ]; then
    cp src/main.cpp src/main.cpp.backup
fi

echo "📝 Using comprehensive struct debug firmware..."
cp src/test_struct_comprehensive.cpp src/main.cpp

echo ""
echo "🔨 Building firmware..."
pio run

if [ $? -ne 0 ]; then
    echo ""
    echo "❌ Build failed!"
    echo "Restoring backup..."
    if [ -f src/main.cpp.backup ]; then
        mv src/main.cpp.backup src/main.cpp
    fi
    exit 1
fi

echo ""
echo "📡 Flashing to ESP32..."
echo "Make sure ONE ESP32 is connected!"
echo ""

pio run --target upload

if [ $? -ne 0 ]; then
    echo ""
    echo "❌ Flash failed!"
    echo "Restoring backup..."
    if [ -f src/main.cpp.backup ]; then
        mv src/main.cpp.backup src/main.cpp
    fi
    exit 1
fi

echo ""
echo "✅ Flash successful!"
echo ""
echo "Next steps:"
echo "  1. Monitor ESP32 output:"
echo "     pio device monitor"
echo "  2. In another terminal, run the comprehensive receiver:"
echo "     cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation"
echo "     gcc -o struct_comprehensive_receiver struct_comprehensive_receiver.c -O3 -Wall"
echo "     sudo ./struct_comprehensive_receiver wlp1s0"
echo ""
