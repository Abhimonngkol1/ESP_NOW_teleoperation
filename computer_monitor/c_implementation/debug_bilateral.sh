#!/bin/bash

# Comprehensive debug script for bilateral_teleop_full_c

echo "===================================="
echo "Bilateral Teleop Debug Runner"
echo "===================================="
echo ""

if [ "$EUID" -ne 0 ]; then
    echo "❌ Must run with sudo"
    exit 1
fi

if [ -z "$1" ]; then
    echo "Usage: sudo $0 <interface>"
    exit 1
fi

INTERFACE=$1

echo "1. Checking interface..."
iwconfig "$INTERFACE" 2>&1 | grep -q "Mode:Monitor"
if [ $? -ne 0 ]; then
    echo "   Setting up monitor mode..."
    ifconfig "$INTERFACE" down
    iwconfig "$INTERFACE" mode monitor  
    ifconfig "$INTERFACE" up
    iwconfig "$INTERFACE" channel 1
fi
echo "   ✅ Monitor mode active"

echo ""
echo "2. Running with strace to catch system call failures..."
echo "   (Ctrl+C to stop)"
echo ""

# Run with strace to see what causes premature exit
strace -f -e trace=recvfrom,sendto,close,exit_group -o /tmp/bilateral_strace.log \
    ./bilateral_teleop_full_c "$INTERFACE" 2>&1 | tee /tmp/bilateral_output.log

echo ""
echo "===================================="
echo "Program stopped. Analyzing..."
echo "===================================="

# Check last few lines of strace
echo ""
echo "Last 20 system calls:"
tail -20 /tmp/bilateral_strace.log

echo ""
echo "Checking for errors in output:"
grep -i "error\|fail\|stop" /tmp/bilateral_output.log | tail -10

echo ""
echo "Full logs saved to:"
echo "  /tmp/bilateral_strace.log"
echo "  /tmp/bilateral_output.log"
