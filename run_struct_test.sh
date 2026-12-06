#!/bin/bash
# Complete ESP32 Struct Debug Test Script
# This script automates the entire struct reverse engineering process

set -e  # Exit on error

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
PROJECT_ROOT="/mnt/hgfs/bilateral_teleop"
C_DIR="$PROJECT_ROOT/computer_monitor/c_implementation"
ESP_DIR="$PROJECT_ROOT/esp_firmware"

echo "╔════════════════════════════════════════════════════════════════════╗"
echo "║        ESP32 Struct Layout Reverse Engineering Test               ║"
echo "╚════════════════════════════════════════════════════════════════════╝"
echo ""

# Step 1: Compile the debug receiver
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo "Step 1: Compiling struct debug receiver..."
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
cd "$C_DIR"
gcc -o struct_debug_receiver struct_debug_receiver.c -O3 -Wall
if [ $? -eq 0 ]; then
    echo "✅ Receiver compiled successfully"
else
    echo "❌ Receiver compilation failed"
    exit 1
fi
echo ""

# Step 2: Check WiFi interface
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo "Step 2: Checking WiFi interface..."
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"

# Find WiFi interface
WIFI_IF=$(iw dev | grep Interface | awk '{print $2}' | head -n1)

if [ -z "$WIFI_IF" ]; then
    echo "❌ No WiFi interface found!"
    echo "   Available interfaces:"
    ip link show
    exit 1
fi

echo "✅ Using WiFi interface: $WIFI_IF"
echo ""

# Step 3: Set up monitor mode
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo "Step 3: Setting up monitor mode on channel 1..."
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"

sudo ifconfig $WIFI_IF down 2>/dev/null || true
sudo iwconfig $WIFI_IF mode monitor 2>/dev/null || true
sudo ifconfig $WIFI_IF up
sudo iwconfig $WIFI_IF channel 1

# Verify mode
MODE=$(iwconfig $WIFI_IF 2>/dev/null | grep Mode | awk -F: '{print $2}' | awk '{print $1}')
CHANNEL=$(iwconfig $WIFI_IF 2>/dev/null | grep Frequency | awk '{print $4}')

if [ "$MODE" == "Monitor" ]; then
    echo "✅ Monitor mode enabled"
    echo "✅ Channel: $CHANNEL"
else
    echo "⚠️  Warning: Mode might not be set correctly"
    echo "   Current mode: $MODE"
fi
echo ""

# Step 4: Instructions for flashing ESP32
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo "Step 4: Flash ESP32 test firmware"
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo ""
echo "IMPORTANT: Before proceeding, you need to flash the test firmware"
echo "to ONE ESP32."
echo ""
echo "Option A: Flash automatically (recommended)"
echo "   Run in another terminal:"
echo "   $ cd $PROJECT_ROOT"
echo "   $ chmod +x flash_struct_test.sh"
echo "   $ ./flash_struct_test.sh"
echo ""
echo "Option B: Flash manually"
echo "   $ cd $ESP_DIR"
echo "   $ pio run --target upload"
echo ""
echo "After flashing, the ESP32 will send test packets every 1 second."
echo ""
read -p "Press Enter when ESP32 is flashed and running, or Ctrl+C to cancel..."
echo ""

# Step 5: Start receiver
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo "Step 5: Starting packet receiver..."
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo ""
echo "The receiver will analyze each packet and show the struct layout."
echo "Press Ctrl+C to stop receiving and see the results."
echo ""
sleep 2

cd "$C_DIR"
sudo ./struct_debug_receiver $WIFI_IF

echo ""
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo "Test complete!"
echo ""
echo "Next steps:"
echo "1. Review the struct layout analysis above"
echo "2. Update bilateral_teleop_full_cv1.c with the correct struct"
echo "3. Test with real simulator firmware to verify"
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
