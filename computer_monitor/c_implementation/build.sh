#!/bin/bash
# Build script for bilateral_teleop_full_c
# Run this on Linux VM: bash build.sh

set -e  # Exit on error

echo "========================================================================"
echo "Building Bilateral Teleoperation Full C Implementation"
echo "========================================================================"
echo ""

# Check if we're in the right directory
if [ ! -f "bilateral_teleop_full_c.c" ]; then
    echo "❌ Error: bilateral_teleop_full_c.c not found"
    echo "   Please run this script from the computer_monitor directory"
    exit 1
fi

# Check for GCC
if ! command -v gcc &> /dev/null; then
    echo "❌ Error: GCC not found"
    echo "   Install with: sudo apt-get install build-essential"
    exit 1
fi

echo "✅ GCC version:"
gcc --version | head -n1
echo ""

# Build
echo "🔨 Compiling bilateral_teleop_full_c.c..."
gcc -O3 -Wall -Wextra -std=c11 -o bilateral_teleop_full_c bilateral_teleop_full_c.c -lm -lpthread

if [ $? -eq 0 ]; then
    echo "✅ Build successful!"
    echo ""
    ls -lh bilateral_teleop_full_c
    echo ""
    echo "📋 Usage:"
    echo "   sudo ./bilateral_teleop_full_c wlp1s0"
    echo ""
    echo "📊 Post-analysis:"
    echo "   python3 analyze_bilateral_logs.py bilateral_log_*.csv"
else
    echo "❌ Build failed"
    exit 1
fi

# Optional: Build receiver too
if [ -f "espnow_receiver.c" ]; then
    echo ""
    echo "🔨 Building espnow_receiver (for testing)..."
    gcc -O3 -Wall -o espnow_receiver espnow_receiver.c -lm
    if [ $? -eq 0 ]; then
        echo "✅ espnow_receiver built successfully"
    fi
fi

echo ""
echo "========================================================================"
echo "✅ Build complete!"
echo "========================================================================"
