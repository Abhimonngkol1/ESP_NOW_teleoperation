#!/bin/bash
# Build script for fast C ESP-NOW library
# Run this in your Linux VM

set -e

echo "============================================"
echo "Building Fast ESP-NOW C Library"
echo "============================================"

# Check if gcc is installed
if ! command -v gcc &> /dev/null; then
    echo "❌ gcc not found! Installing..."
    sudo apt-get update
    sudo apt-get install -y build-essential
fi

# Clean previous builds
echo ""
echo "Cleaning previous builds..."
make clean 2>/dev/null || true

# Build shared library
echo ""
echo "Building libespnow_fast.so..."
gcc -O3 -Wall -Wextra -std=gnu99 -D_GNU_SOURCE -shared -fPIC -o libespnow_fast.so espnow_fast.c -lpthread

# Check if build succeeded
if [ -f "libespnow_fast.so" ]; then
    echo ""
    echo "✅ Build successful!"
    echo ""
    ls -lh libespnow_fast.so
    echo ""
    echo "Next steps:"
    echo "1. Setup WiFi in monitor mode:"
    echo "   sudo bash prep.sh wlp1s0 1"
    echo ""
    echo "2. Run the fast monitor:"
    echo "   sudo python3 monitor_fast_c.py wlp1s0"
    echo ""
else
    echo ""
    echo "❌ Build failed!"
    exit 1
fi
