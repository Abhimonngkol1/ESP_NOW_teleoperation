#!/bin/bash

# Collision Test Runner
# Runs the collision test in all three modes to compare packet loss

INTERFACE="wlp1s0"  # Change this to your WiFi interface
DURATION=30         # Test duration in seconds

echo "======================================================================"
echo "                    PACKET COLLISION TEST SUITE                       "
echo "======================================================================"
echo ""
echo "This script will run three tests to determine if simultaneous TX/RX"
echo "causes packet collisions and increased packet loss:"
echo ""
echo "  1. RX_ONLY:  Only receive packets (no TX)"
echo "  2. TX_ONLY:  Only send packets (no RX thread)"
echo "  3. PID MODE: Bilateral teleoperation with Ben Katz impedance control"
echo ""
echo "Interface: $INTERFACE"
echo "Duration:  $DURATION seconds per test"
echo ""
echo "Press Enter to start, or Ctrl+C to cancel..."
read

cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Test 1: RX Only
echo ""
echo "======================================================================"
echo "                    TEST 1: RX ONLY MODE                             "
echo "======================================================================"
echo ""
echo "Starting RX-only test (no TX interference)..."
echo ""
sudo ./collision_test rx_only $INTERFACE $DURATION
echo ""
echo "RX-only test complete!"
echo ""
echo "Press Enter to continue to TX-only test..."
read

# Test 2: TX Only
echo ""
echo "======================================================================"
echo "                    TEST 2: TX ONLY MODE                             "
echo "======================================================================"
echo ""
echo "Starting TX-only test (no RX thread)..."
echo ""
sudo ./collision_test tx_only $INTERFACE $DURATION
echo ""
echo "TX-only test complete!"
echo ""
echo "Press Enter to continue to PID mode test..."
read

# Test 3: Basic PID (bidirectional)
echo ""
echo "======================================================================"
echo "                    TEST 3: BASIC PID MODE                           "
echo "======================================================================"
echo ""
echo "Starting PID mode test (bidirectional communication)..."
echo ""
sudo ./collision_test pid $INTERFACE $DURATION
echo ""
echo "PID mode test complete!"
echo ""

# Summary
echo ""
echo "======================================================================"
echo "                         TEST SUMMARY                                 "
echo "======================================================================"
echo ""
echo "All three tests completed! Compare the results to determine if"
echo "bidirectional communication (PID mode) has higher packet loss than"
echo "RX-only or TX-only modes."
echo ""
echo "Key metrics to compare:"
echo "  - Packet loss rate (Motor 1 & 2)"
echo "  - Own TX multiplier (TX_ONLY vs PID)"
echo "  - Checksum failures"
echo ""
echo "If PID mode shows significantly higher loss, then simultaneous TX/RX"
echo "is likely causing packet collisions."
echo ""
