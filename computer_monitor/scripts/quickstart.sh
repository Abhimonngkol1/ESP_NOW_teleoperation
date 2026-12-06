#!/bin/bash
# Quick Start Script for Bilateral Teleoperation Full C
# Prepares WiFi interface and starts the controller

INTERFACE="wlp1s0"
CHANNEL="1"

echo "========================================================================"
echo "Bilateral Teleoperation - Quick Start"
echo "========================================================================"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo "❌ Please run with sudo:"
    echo "   sudo bash quickstart.sh"
    exit 1
fi

# Check if binary exists
if [ ! -f "bilateral_teleop_full_c" ]; then
    echo "❌ binary not found. Building first..."
    if [ -f "build.sh" ]; then
        bash build.sh
    else
        echo "❌ build.sh not found. Please compile manually:"
        echo "   gcc -O3 -Wall -o bilateral_teleop_full_c bilateral_teleop_full_c.c -lm -lpthread"
        exit 1
    fi
fi

echo "📡 Setting up WiFi interface: $INTERFACE"
echo ""

# Bring interface down
echo "   Bringing interface down..."
ifconfig $INTERFACE down

# Set monitor mode
echo "   Setting monitor mode..."
iwconfig $INTERFACE mode monitor

# Bring interface up
echo "   Bringing interface up..."
ifconfig $INTERFACE up

# Set channel
echo "   Setting channel $CHANNEL..."
iwconfig $INTERFACE channel $CHANNEL

# Verify
echo ""
echo "✅ Interface configured:"
iwconfig $INTERFACE 2>&1 | grep -E "Mode:|Frequency:|Tx-Power:"

echo ""
echo "========================================================================"
echo "🚀 Starting bilateral_teleop_full_c..."
echo "========================================================================"
echo ""

# Run controller
./bilateral_teleop_full_c $INTERFACE

# Cleanup on exit
echo ""
echo "📡 Restoring interface to managed mode..."
ifconfig $INTERFACE down
iwconfig $INTERFACE mode managed
ifconfig $INTERFACE up

echo "✅ Done!"
