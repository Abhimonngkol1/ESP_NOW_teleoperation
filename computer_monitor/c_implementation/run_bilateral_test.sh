#!/bin/bash
# Test bilateral_teleop_full_c with proper output capture
# No timeout - manual Ctrl+C to stop

cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

echo "========================================"
echo "Starting bilateral_teleop_full_cv1 test"
echo "========================================"
echo ""
echo "Press Ctrl+C to stop after 10-15 seconds"
echo ""

# Run without timeout, with unbuffered output
sudo stdbuf -oL -eL ./bilateral_teleop_full_cv1 wlp1s0
