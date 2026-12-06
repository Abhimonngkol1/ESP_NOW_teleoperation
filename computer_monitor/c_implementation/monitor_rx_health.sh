#!/bin/bash

# Monitor RX Health for bilateral_teleop_full_c
# This script watches for signs of the RX thread hanging or packet loss

PROG_NAME="bilateral_teleop_full_c"
CHECK_INTERVAL=2

echo "=========================================================================="
echo "RX Health Monitor for $PROG_NAME"
echo "=========================================================================="
echo "This script monitors:"
echo "  1. Process existence and thread count"
echo "  2. Socket buffer usage (kernel drops)"
echo "  3. CPU usage per thread"
echo "  4. Socket statistics from /proc/net/packet"
echo "  5. Real-time packet rate"
echo ""
echo "Press Ctrl+C to stop"
echo "=========================================================================="
echo ""

# Initialize counters
last_rx_count=0
last_time=$(date +%s)

while true; do
    clear
    echo "=========================================================================="
    echo "RX HEALTH MONITOR - $(date '+%Y-%m-%d %H:%M:%S')"
    echo "=========================================================================="
    echo ""
    
    # Check if process is running (use -f to match full command line)
    PID=$(pgrep -f $PROG_NAME | head -1)
    if [ -z "$PID" ]; then
        echo "❌ ERROR: $PROG_NAME is not running!"
        echo ""
        echo "To start it:"
        echo "  sudo ./bilateral_teleop_full_c wlp1s0"
        sleep $CHECK_INTERVAL
        continue
    fi
    
    echo "✅ Process running (PID: $PID)"
    echo ""
    
    # Thread information
    echo "─────────────────────────────────────────────────────────────────────"
    echo "THREADS:"
    echo "─────────────────────────────────────────────────────────────────────"
    ps -eLf | grep $PID | grep -v grep | head -10
    echo ""
    
    # CPU usage per thread
    echo "─────────────────────────────────────────────────────────────────────"
    echo "CPU USAGE (per thread):"
    echo "─────────────────────────────────────────────────────────────────────"
    top -b -n 1 -H -p $PID | tail -n +8 | head -10
    echo ""
    
    # Socket statistics
    echo "─────────────────────────────────────────────────────────────────────"
    echo "SOCKET BUFFER STATUS:"
    echo "─────────────────────────────────────────────────────────────────────"
    
    # Get socket info
    ss -anp 2>/dev/null | grep $PID | grep -v LISTEN | while read line; do
        echo "Socket: $line"
    done
    echo ""
    
    # Packet statistics from /proc/net/packet
    echo "─────────────────────────────────────────────────────────────────────"
    echo "KERNEL PACKET SOCKET STATS:"
    echo "─────────────────────────────────────────────────────────────────────"
    echo "Format: sk RefCnt Type Proto Iface R Rmem User Inode Drops"
    cat /proc/net/packet | head -1
    cat /proc/net/packet | grep -v "sk" | while read line; do
        drops=$(echo $line | awk '{print $10}')
        if [ "$drops" != "0" ]; then
            echo "⚠️  $line  (DROPS DETECTED!)"
        else
            echo "✅ $line"
        fi
    done
    echo ""
    
    # Check system socket buffer limits
    echo "─────────────────────────────────────────────────────────────────────"
    echo "SYSTEM SOCKET BUFFER LIMITS:"
    echo "─────────────────────────────────────────────────────────────────────"
    echo "RX Buffer Default: $(cat /proc/sys/net/core/rmem_default) bytes"
    echo "RX Buffer Max:     $(cat /proc/sys/net/core/rmem_max) bytes"
    
    # Calculate if limits are sufficient
    default=$(cat /proc/sys/net/core/rmem_default)
    max=$(cat /proc/sys/net/core/rmem_max)
    
    if [ $max -lt 4194304 ]; then
        echo "⚠️  WARNING: rmem_max is less than 4MB"
        echo "   To increase: sudo sysctl -w net.core.rmem_max=8388608"
    else
        echo "✅ rmem_max is sufficient"
    fi
    echo ""
    
    # Try to get packet count from program output (if logging)
    echo "─────────────────────────────────────────────────────────────────────"
    echo "PACKET RATE ESTIMATION:"
    echo "─────────────────────────────────────────────────────────────────────"
    
    # This is a rough estimate - actual rate should be checked from program output
    current_time=$(date +%s)
    time_diff=$((current_time - last_time))
    
    if [ $time_diff -ge $CHECK_INTERVAL ]; then
        # Try to estimate from netstat or other sources
        echo "Check program output for actual packet statistics"
        echo "(RX rate should be ~500 packets/sec for 2 motors @ 250Hz)"
        last_time=$current_time
    fi
    echo ""
    
    # Memory usage
    echo "─────────────────────────────────────────────────────────────────────"
    echo "MEMORY USAGE:"
    echo "─────────────────────────────────────────────────────────────────────"
    ps -p $PID -o pid,vsz,rss,pmem,comm
    echo ""
    
    # Check for recent logs
    echo "─────────────────────────────────────────────────────────────────────"
    echo "RECENT LOG FILES:"
    echo "─────────────────────────────────────────────────────────────────────"
    ls -lth data/bilateral_log_*.csv 2>/dev/null | head -3
    echo ""
    
    echo "=========================================================================="
    echo "Next update in $CHECK_INTERVAL seconds... (Ctrl+C to stop)"
    echo "=========================================================================="
    
    sleep $CHECK_INTERVAL
done
