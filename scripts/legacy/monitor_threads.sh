#!/bin/bash
# Monitor thread CPU affinity and real-time priorities for bilateral_teleop_full_c
# Usage: ./monitor_threads.sh

echo "=========================================="
echo "  Bilateral Teleop Thread Monitor"
echo "=========================================="
echo ""

# Check if program is running
PID=$(pgrep -x bilateral_teleo)

if [ -z "$PID" ]; then
    echo "❌ bilateral_teleop_full_c is not running"
    echo ""
    echo "Start it with:"
    echo "  sudo ./bilateral_teleop_full_c wlp1s0"
    exit 1
fi

echo "✅ Found process PID: $PID"
echo ""

echo "=========================================="
echo "  Thread CPU Assignments (PSR column)"
echo "=========================================="
ps -eLo pid,tid,comm,psr,policy,rtprio,stat | head -1
ps -eLo pid,tid,comm,psr,policy,rtprio,stat | grep bilateral_teleo
echo ""

echo "Expected CPU assignments:"
echo "  RX Thread:      CPU 0 (SCHED_FIFO, priority 99)"
echo "  Control Thread: CPU 1 (SCHED_FIFO, priority 90)"
echo "  Status Thread:  CPU 2 (SCHED_FIFO, priority 50)"
echo ""

echo "=========================================="
echo "  Per-Core CPU Usage (press 'q' to quit)"
echo "=========================================="
echo ""
echo "Press Enter to start top..."
read

# Run top with thread view, showing per-core CPU usage
top -H -p $PID
