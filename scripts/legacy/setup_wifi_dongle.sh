#!/bin/bash
# WiFi Dongle Setup Script for Bilateral Teleop
# Usage: ./setup_wifi_dongle.sh <interface_name> [channel]

set -e

if [ "$#" -lt 1 ]; then
    echo "Usage: $0 <interface_name> [channel]"
    echo "Example: $0 wlx1cbfce61c0f9 1"
    echo ""
    echo "Available interfaces:"
    ip link show | grep -E "^[0-9]+:" | grep -v "lo:" | sed 's/://g' | awk '{print "  - " $2}'
    exit 1
fi

INTERFACE=$1
CHANNEL=${2:-1}  # Default to channel 1 if not specified

echo "======================================================================="
echo "Setting up WiFi interface: $INTERFACE"
echo "Channel: $CHANNEL (2.4GHz)"
echo "======================================================================="

# Check if interface exists
if ! ip link show "$INTERFACE" &> /dev/null; then
    echo "❌ Error: Interface $INTERFACE not found!"
    echo ""
    echo "Available interfaces:"
    ip link show | grep -E "^[0-9]+:" | grep -v "lo:" | sed 's/://g' | awk '{print "  - " $2}'
    exit 1
fi

echo "✓ Interface found"

# Kill any processes that might interfere
echo "Checking for interfering processes..."
sudo killall wpa_supplicant 2>/dev/null || true
sudo killall NetworkManager 2>/dev/null || true

# Unblock WiFi if needed
echo "Unblocking WiFi..."
sudo rfkill unblock wifi

# Bring interface down
echo "Bringing interface down..."
sudo ip link set "$INTERFACE" down

# Set monitor mode
echo "Setting monitor mode..."
sudo iw dev "$INTERFACE" set type monitor

# Bring interface up
echo "Bringing interface up..."
sudo ip link set "$INTERFACE" up

# Set channel
echo "Setting channel $CHANNEL..."
sudo iw dev "$INTERFACE" set channel "$CHANNEL"

# Verify setup
echo ""
echo "======================================================================="
echo "WiFi Interface Configuration:"
echo "======================================================================="
iw dev "$INTERFACE" info

echo ""
echo "✅ Setup complete!"
echo ""
echo "To run the bilateral teleop system:"
echo "  Mode 1 (RX+unpack only):    sudo ./computer_monitor/c_implementation/test_collision $INTERFACE rx"
echo "  Mode 2 (RX+unpack+TX):      sudo ./computer_monitor/c_implementation/test_collision $INTERFACE rxtx"
echo "  Mode 3 (Full PID control):  sudo ./computer_monitor/c_implementation/test_collision $INTERFACE pid"
echo ""
