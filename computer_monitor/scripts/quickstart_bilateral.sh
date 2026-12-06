#!/bin/bash
# Quickstart script for bilateral_teleop_full_c
# Prepares interface and runs the full C control system

if [ "$EUID" -ne 0 ]; then
    echo "❌ Please run as root: sudo bash $0"
    exit 1
fi

INTERFACE=${1:-wlp1s0}
CHANNEL=${2:-1}

echo "========================================================================"
echo "Bilateral Teleoperation - Quickstart"
echo "========================================================================"
echo "Interface: $INTERFACE"
echo "Channel: $CHANNEL"
echo ""

# Step 1: Prepare interface
echo "📡 Step 1: Preparing WiFi interface in monitor mode..."
bash prep.sh $INTERFACE $CHANNEL
if [ $? -ne 0 ]; then
    echo "❌ Failed to prepare interface"
    exit 1
fi
echo "✅ Interface prepared"
echo ""

# Step 2: Disable power management
echo "⚡ Step 2: Disabling WiFi power management..."
iwconfig $INTERFACE power off 2>/dev/null
POWER_STATUS=$(iwconfig $INTERFACE 2>&1 | grep "Power Management" | awk -F: '{print $2}')
if [ -z "$POWER_STATUS" ]; then
    echo "⚠️  Could not check power management status"
else
    echo "   Power Management: $POWER_STATUS"
fi
echo ""

# Step 3: Check if binary exists
echo "🔧 Step 3: Checking binary..."
if [ ! -f "bilateral_teleop_full_c" ]; then
    echo "⚠️  Binary not found, compiling..."
    gcc -O3 -Wall -Wextra -std=c11 -o bilateral_teleop_full_c bilateral_teleop_full_c.c -lm -lpthread
    if [ $? -ne 0 ]; then
        echo "❌ Compilation failed"
        exit 1
    fi
    echo "✅ Compilation successful"
fi
echo "✅ Binary ready"
echo ""

# Step 4: Run
echo "========================================================================"
echo "🚀 Starting Bilateral Teleoperation Control"
echo "========================================================================"
echo "Features enabled:"
echo "  ✅ Kalman filtering"
echo "  ✅ Disturbance observer"
echo "  ✅ Adaptive impedance control"
echo "  ✅ Contact detection"
echo "  ✅ CSV logging"
echo ""
echo "Press Ctrl+C to stop"
echo "========================================================================"
echo ""

./bilateral_teleop_full_c $INTERFACE

echo ""
echo "========================================================================"
echo "Shutdown complete"
echo "========================================================================"
echo ""
echo "📊 Log files created:"
ls -lh bilateral_log_*.csv 2>/dev/null | tail -5
echo ""
echo "📈 Analyze with:"
echo "   python3 analyze_bilateral_logs.py bilateral_log_*.csv"
