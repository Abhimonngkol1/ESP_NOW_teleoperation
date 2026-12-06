#!/bin/bash
# WiFi Monitor Mode Setup Script
# Usage: sudo ./prep.sh wlp1s0
# 
# This script ONLY sets up monitor mode once at the beginning of your session.
# DO NOT call this repeatedly - it can cause the WiFi interface to malfunction!

INTERFACE="${1:-wlp1s0}"
CHANNEL="${2:-1}"

echo "╔════════════════════════════════════════════════════════════════╗"
echo "║          WiFi Monitor Mode Setup                               ║"
echo "╚════════════════════════════════════════════════════════════════╝"
echo ""
echo "Interface: $INTERFACE"
echo "Channel:   $CHANNEL"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo "❌ Please run as root (sudo)"
    exit 1
fi

# Check if interface exists
if ! ip link show "$INTERFACE" &> /dev/null; then
    echo "❌ Interface $INTERFACE not found!"
    echo ""
    echo "Available interfaces:"
    ip link show | grep -E "^[0-9]+" | awk '{print "  - " $2}' | sed 's/://g'
    exit 1
fi

echo "⚠️  WARNING: Only run this ONCE per session!"
echo "   Running it multiple times can break monitor mode."
echo ""
read -p "Continue? (y/n) " -n 1 -r
echo
if [[ ! $REPLY =~ ^[Yy]$ ]]; then
    echo "Aborted."
    exit 1
fi

echo ""
echo "📡 Setting up monitor mode..."
echo ""

# Stop interfering services
echo "1. Stopping NetworkManager..."
systemctl stop NetworkManager 2>/dev/null || true
sleep 1

# Bring interface down
echo "2. Bringing interface down..."
ifconfig "$INTERFACE" down
sleep 1

# Set monitor mode
echo "3. Setting monitor mode..."
iwconfig "$INTERFACE" mode monitor
if [ $? -ne 0 ]; then
    echo "❌ Failed to set monitor mode"
    exit 1
fi
sleep 1

# Bring interface up
echo "4. Bringing interface up..."
ifconfig "$INTERFACE" up
sleep 1

# Set channel
echo "5. Setting channel $CHANNEL..."
iwconfig "$INTERFACE" channel "$CHANNEL"
if [ $? -ne 0 ]; then
    echo "⚠️  Warning: Failed to set channel"
fi
sleep 1

echo ""
echo "✅ Monitor mode setup complete!"
echo ""

# Verify setup
echo "Current status:"
iwconfig "$INTERFACE" 2>/dev/null | grep -E "(Mode|Frequency|Channel)" | sed 's/^/  /'
echo ""

echo "╔════════════════════════════════════════════════════════════════╗"
echo "║  You can now run your programs without monitor mode setup!    ║"
echo "║                                                                ║"
echo "║  Python:  sudo python3 core/monitor_with_metrics.py           ║"
echo "║  C:       sudo ./espnow_receiver $INTERFACE                    ║"
echo "║  Compare: sudo ./compare_python_vs_c.sh $INTERFACE             ║"
echo "╚════════════════════════════════════════════════════════════════╝"
echo ""
echo "⚠️  Remember: Do NOT run this script again until you reboot!"
echo ""
