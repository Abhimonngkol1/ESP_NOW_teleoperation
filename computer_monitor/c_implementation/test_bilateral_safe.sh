#!/bin/bash

# Safe test script for bilateral_teleop_full_c
# This script adds extra safety checks and diagnostics

if [ "$EUID" -ne 0 ]; then
    echo "❌ This script must be run with sudo"
    exit 1
fi

if [ -z "$1" ]; then
    echo "Usage: sudo $0 <interface>"
    echo "Example: sudo $0 wlp1s0"
    exit 1
fi

INTERFACE=$1

echo "================================"
echo "Safe Bilateral Teleop Test"
echo "================================"
echo ""

# Check if interface exists
if ! ip link show "$INTERFACE" > /dev/null 2>&1; then
    echo "❌ Interface $INTERFACE does not exist"
    exit 1
fi

echo "✅ Interface $INTERFACE exists"

# Check if in monitor mode
MODE=$(iwconfig "$INTERFACE" 2>&1 | grep Mode | awk '{print $1}')
if [[ ! "$MODE" =~ "Mode:Monitor" ]]; then
    echo "⚠️  Interface not in monitor mode"
    echo "   Setting up monitor mode..."
    ifconfig "$INTERFACE" down
    iwconfig "$INTERFACE" mode monitor
    ifconfig "$INTERFACE" up
    iwconfig "$INTERFACE" channel 1
    sleep 1
fi

echo "✅ Interface in monitor mode"

# Check if data directory exists
mkdir -p data
echo "✅ Data directory ready"

# Check if executable exists and is executable
if [ ! -x "./bilateral_teleop_full_c" ]; then
    echo "⚠️  bilateral_teleop_full_c not found or not executable"
    echo "   Compiling..."
    gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O2 -Wall -lm -lpthread
    if [ $? -ne 0 ]; then
        echo "❌ Compilation failed"
        exit 1
    fi
    echo "✅ Compiled successfully"
fi

echo "✅ Executable ready"
echo ""

# Set core dump size (helpful for debugging crashes)
ulimit -c unlimited

# Enable core dumps in current directory
echo "core" > /proc/sys/kernel/core_pattern 2>/dev/null || true

echo "🚀 Starting bilateral_teleop_full_c..."
echo "   Press Ctrl+C to stop"
echo "   If it crashes, check for 'core' file in current directory"
echo ""

# Run with timeout as a safety measure (can be commented out for long-term runs)
timeout 300 ./bilateral_teleop_full_c "$INTERFACE"

EXIT_CODE=$?

echo ""
echo "================================"
echo "Test completed with exit code: $EXIT_CODE"

if [ $EXIT_CODE -eq 124 ]; then
    echo "⏱️  Program stopped due to 300 second timeout (safety measure)"
    echo "   To run longer, edit this script and remove 'timeout 300'"
elif [ $EXIT_CODE -ne 0 ] && [ $EXIT_CODE -ne 130 ]; then
    echo "⚠️  Program exited with error code: $EXIT_CODE"
    if [ -f "core" ]; then
        echo "   Core dump found. To analyze:"
        echo "   gdb ./bilateral_teleop_full_c core"
    fi
else
    echo "✅ Program exited normally"
fi

# Check for segmentation fault
if [ $EXIT_CODE -eq 139 ]; then
    echo "❌ SEGMENTATION FAULT detected!"
    echo "   This means the program tried to access invalid memory"
    echo "   Check the code for:"
    echo "   - Buffer overflows"
    echo "   - NULL pointer dereferences"
    echo "   - Mutex deadlocks"
fi

echo "================================"
