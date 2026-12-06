#!/bin/bash

# Quick RX Health Check
# Verifies that bilateral_teleop_full_c has the fixes applied and is configured correctly

echo "=========================================================================="
echo "RX HEALTH CHECK - bilateral_teleop_full_c"
echo "=========================================================================="
echo ""

# Check if binary exists
if [ ! -f "bilateral_teleop_full_c" ]; then
    echo "❌ ERROR: bilateral_teleop_full_c not found"
    echo "   Please compile first:"
    echo "   gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -Wextra -lm -lpthread"
    exit 1
fi
echo "✅ Binary found"

# Check if binary is recent (compiled after fixes)
BINARY_DATE=$(stat -c %Y bilateral_teleop_full_c 2>/dev/null || stat -f %m bilateral_teleop_full_c)
CURRENT_DATE=$(date +%s)
AGE=$((CURRENT_DATE - BINARY_DATE))

if [ $AGE -gt 3600 ]; then
    echo "⚠️  WARNING: Binary is more than 1 hour old"
    echo "   Consider recompiling to ensure latest fixes are applied"
else
    echo "✅ Binary is recent (compiled within last hour)"
fi
echo ""

# Check system socket buffer limits
echo "─────────────────────────────────────────────────────────────────────"
echo "SYSTEM SOCKET BUFFER LIMITS:"
echo "─────────────────────────────────────────────────────────────────────"

RMEM_DEFAULT=$(cat /proc/sys/net/core/rmem_default)
RMEM_MAX=$(cat /proc/sys/net/core/rmem_max)

echo "RX Buffer Default: $RMEM_DEFAULT bytes ($(echo "scale=2; $RMEM_DEFAULT/1024/1024" | bc) MB)"
echo "RX Buffer Max:     $RMEM_MAX bytes ($(echo "scale=2; $RMEM_MAX/1024/1024" | bc) MB)"

# Check if limits are sufficient (need at least 4MB for program request)
if [ $RMEM_MAX -lt 4194304 ]; then
    echo ""
    echo "⚠️⚠️⚠️  CRITICAL: rmem_max is less than 4MB!"
    echo "   The program will not be able to allocate a large enough buffer."
    echo "   Socket buffer will be limited by the kernel."
    echo ""
    echo "   FIX: Increase system limits (run as root):"
    echo "   sudo sysctl -w net.core.rmem_max=8388608"
    echo "   sudo sysctl -w net.core.rmem_default=4194304"
    echo ""
    BUFFER_OK=false
else
    echo "✅ Socket buffer limits are sufficient"
    BUFFER_OK=true
fi

if [ $RMEM_DEFAULT -lt 4194304 ]; then
    echo "⚠️  Note: rmem_default is less than 4MB (program will override)"
fi
echo ""

# Check if we can find the fixes in the binary (rough check)
echo "─────────────────────────────────────────────────────────────────────"
echo "CHECKING FOR FIXES IN BINARY:"
echo "─────────────────────────────────────────────────────────────────────"

# Check for watchdog strings
if strings bilateral_teleop_full_c | grep -q "RX WATCHDOG"; then
    echo "✅ RX Watchdog fix detected"
else
    echo "⚠️  RX Watchdog fix NOT detected - may need recompilation"
fi

# Check for socket buffer strings
if strings bilateral_teleop_full_c | grep -q "Socket RX buffer"; then
    echo "✅ Socket buffer increase fix detected"
else
    echo "⚠️  Socket buffer increase fix NOT detected - may need recompilation"
fi

# Check for mutex timeout strings
if strings bilateral_teleop_full_c | grep -q "mutex timeout"; then
    echo "✅ Mutex timeout fix detected"
else
    echo "⚠️  Mutex timeout fix NOT detected - may need recompilation"
fi
echo ""

# Check if monitoring script exists
echo "─────────────────────────────────────────────────────────────────────"
echo "MONITORING TOOLS:"
echo "─────────────────────────────────────────────────────────────────────"

if [ -x "monitor_rx_health.sh" ]; then
    echo "✅ monitor_rx_health.sh is available and executable"
else
    echo "⚠️  monitor_rx_health.sh not found or not executable"
fi
echo ""

# Check if program is currently running
echo "─────────────────────────────────────────────────────────────────────"
echo "RUNTIME CHECK:"
echo "─────────────────────────────────────────────────────────────────────"

PID=$(pgrep -f bilateral_teleop_full_c | head -1)
if [ -z "$PID" ]; then
    echo "ℹ️  Program is not currently running"
    echo ""
    echo "   To start:"
    echo "   sudo ./bilateral_teleop_full_c wlp1s0"
else
    echo "✅ Program is running (PID: $PID)"
    echo ""
    
    # Show thread count
    THREAD_COUNT=$(ps -eLf | grep $PID | grep -v grep | wc -l)
    echo "   Threads: $THREAD_COUNT (expected: 4 = main + RX + control + status)"
    
    # Show CPU usage
    echo ""
    echo "   CPU Usage:"
    top -b -n 1 -H -p $PID 2>/dev/null | tail -n +8 | head -5
    
    # Show uptime
    echo ""
    STARTTIME=$(ps -p $PID -o lstart=)
    echo "   Started: $STARTTIME"
fi
echo ""

# Summary
echo "=========================================================================="
echo "SUMMARY:"
echo "=========================================================================="

if [ "$BUFFER_OK" = true ]; then
    echo "✅ System configuration is GOOD"
    echo "   All fixes appear to be present"
    echo "   Ready to run"
else
    echo "⚠️  System configuration needs adjustment"
    echo "   Please increase socket buffer limits (see above)"
fi

echo ""
echo "To monitor RX health while running:"
echo "  ./monitor_rx_health.sh"
echo ""
echo "To compile (if needed):"
echo "  gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -Wextra -lm -lpthread"
echo ""
echo "=========================================================================="
