#!/bin/bash

# Packet Collision Test - Test TX/RX interference theory
# Tests if simultaneous TX and RX cause packet loss

set -e

INTERFACE=${1:-wlp1s0}
DURATION=${2:-30}

echo "╔════════════════════════════════════════════════════════════════════╗"
echo "║           PACKET COLLISION TEST - TX/RX INTERFERENCE              ║"
echo "╚════════════════════════════════════════════════════════════════════╝"
echo ""
echo "Interface: $INTERFACE"
echo "Duration: $DURATION seconds per test"
echo ""



# Compile test program if needed
if [ ! -f "./test_collision" ]; then
    echo "🔨 Compiling test_collision..."
    gcc -o test_collision test_collision.c -O3 -Wall -Wextra -lm -lpthread
    echo "✅ Compiled successfully"
    echo ""
fi

# Test 1: RX + Unpack Only
echo "═══════════════════════════════════════════════════════════════════════"
echo "TEST 1: RX + UNPACK ONLY (Receive and parse packets, NO transmission)"
echo "═══════════════════════════════════════════════════════════════════════"
echo "This tests baseline packet loss from WiFi reception + parsing"
echo "Running for $DURATION seconds..."
timeout $DURATION sudo ./test_collision $INTERFACE rx || true
echo ""
read -p "Press Enter to continue to next test..."
echo ""

# Test 2: RX + Unpack + TX
echo "═══════════════════════════════════════════════════════════════════════"
echo "TEST 2: RX + UNPACK + TX (Receive, parse, and send dummy commands)"
echo "═══════════════════════════════════════════════════════════════════════"
echo "This tests if TX causes packet loss (collision theory)"
echo "Running for $DURATION seconds..."
timeout $DURATION sudo ./test_collision $INTERFACE rxtx || true
echo ""
read -p "Press Enter to continue to next test..."
echo ""

# Test 3: RX + Unpack + PID Control + TX
echo "═══════════════════════════════════════════════════════════════════════"
echo "TEST 3: RX + UNPACK + PID CONTROL + TX (Full bilateral control loop)"
echo "═══════════════════════════════════════════════════════════════════════"
echo "This tests if control processing causes packet loss (CPU load theory)"
echo "Running for $DURATION seconds..."
timeout $DURATION sudo ./test_collision $INTERFACE pid || true
echo ""

echo "╔════════════════════════════════════════════════════════════════════╗"
echo "║                      TEST COMPLETE                                 ║"
echo "╚════════════════════════════════════════════════════════════════════╝"
echo ""
echo "📊 INTERPRETATION GUIDE:"
echo ""
echo "Test 1 (RX + unpack only):"
echo "   - This is your BASELINE packet loss"
echo "   - Should be <5% if WiFi reception is good"
echo "   - If >20%, problem is WiFi hardware or interference"
echo ""
echo "Test 2 (RX + unpack + TX):"
echo "   - Compare loss % to Test 1"
echo "   - If MUCH HIGHER (>10% increase), TX/RX collision is the issue"
echo "   - If SIMILAR to Test 1, collision is NOT the problem"
echo ""
echo "Test 3 (RX + unpack + PID + TX):"
echo "   - Compare loss % to Test 2"
echo "   - If MUCH HIGHER than Test 2, control processing causes CPU overload"
echo "   - If SIMILAR to Test 2, control loop is not the bottleneck"
echo ""
echo "🎯 DIAGNOSIS:"
echo "   Loss increases at Test 2 → TX/RX collision (half-duplex WiFi)"
echo "   Loss increases at Test 3 → CPU overload from control loop"
echo "   Loss high at Test 1 → WiFi hardware or interference issue"
