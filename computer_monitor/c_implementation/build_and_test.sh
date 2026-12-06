#!/bin/bash
# Quick build and test script for fast C implementation

set -e

echo "=========================================="
echo "Fast ESP-NOW Implementation - Build & Test"
echo "=========================================="

# Check if in correct directory
if [ ! -f "espnow_fast.c" ]; then
    echo "❌ Error: espnow_fast.c not found"
    echo "   Run this script from computer_monitor directory"
    exit 1
fi

# Build library
echo ""
echo "Step 1: Building C library..."
make clean
make libespnow_fast.so

if [ ! -f "libespnow_fast.so" ]; then
    echo "❌ Build failed!"
    exit 1
fi

echo "✅ libespnow_fast.so built successfully"

# Make test script executable
chmod +x test_fast_setup.py

# Run tests
echo ""
echo "Step 2: Running setup tests..."
echo ""

python3 test_fast_setup.py

echo ""
echo "=========================================="
echo "Build complete!"
echo "=========================================="
echo ""
echo "Next steps:"
echo "1. Put WiFi interface in monitor mode (if not already):"
echo "   sudo ifconfig wlp1s0 down"
echo "   sudo iwconfig wlp1s0 mode monitor"
echo "   sudo ifconfig wlp1s0 up"
echo "   sudo iwconfig wlp1s0 channel 1"
echo ""
echo "2. Get ESP32 MAC addresses from serial output"
echo ""
echo "3. Run the fast monitor (BROADCAST mode):"
echo "   sudo python3 monitor_fast_c.py wlp1s0"
echo ""
echo "4. Compare with original Python implementation:"
echo "   sudo python3 monitor_with_metrics.py wlp1s0"
echo ""
echo "Expected improvement: 2x faster latency (~5ms vs ~12ms)"
echo "=========================================="
