#!/bin/bash

# Test script for bilateral_teleop_full_c
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

echo "Starting bilateral_teleop_full_c test..."
sudo ./bilateral_teleop_full_c wlp1s0 > test_output.txt 2>&1 &
PID=$!

echo "Running for 10 seconds (PID: $PID)..."
sleep 10

echo "Stopping..."
sudo kill -INT $PID 2>/dev/null
sleep 2

echo ""
echo "=== OUTPUT ==="
cat test_output.txt
echo ""
echo "=== TEST COMPLETE ==="
