#!/bin/bash

# Quick test of the timeout mechanism
# This simulates what the comparison script does

echo "Testing timeout mechanism..."
echo ""
echo "Starting 20-second test with countdown..."
echo "(This simulates the architecture comparison test)"
echo ""

# Simulate a program that runs forever
sleep 999999 &
TEST_PID=$!

TEST_DURATION=20

# Wait for specified duration with countdown
for i in $(seq $TEST_DURATION -5 1); do
    if ! kill -0 $TEST_PID 2>/dev/null; then
        echo "⚠️  Program stopped unexpectedly"
        break
    fi
    echo -ne "\r⏱️  Time remaining: ${i}s   "
    sleep 5
done

# Kill the process if still running
if kill -0 $TEST_PID 2>/dev/null; then
    echo -ne "\r⏹️  Stopping test...                    "
    kill -SIGINT $TEST_PID 2>/dev/null
    sleep 1
    # Force kill if still alive
    if kill -0 $TEST_PID 2>/dev/null; then
        kill -9 $TEST_PID 2>/dev/null
    fi
fi

echo ""
echo "✅ Test complete!"
echo ""
echo "This is how the comparison script will now work."
echo "You'll see a countdown every 5 seconds."
