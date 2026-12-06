#!/bin/bash
# Usage: sudo bash prep.sh wlp1s0 1
# Robust monitor mode setup with multiple retry attempts

if [ $# -ne 2 ]; then
    echo "Usage: $0 <interface> <channel>"
    echo "Example: $0 wlp1s0 1"
    exit 1
fi

INTERFACE=$1
CHANNEL=$2

echo "=== Robust Monitor Mode Setup ==="
echo "Interface: $INTERFACE, Channel: $CHANNEL"

# Function to setup monitor mode with retries
setup_monitor_mode() {
    local attempt=1
    local max_attempts=2
    
    while [ $attempt -le $max_attempts ]; do
        echo "--- Attempt $attempt of $max_attempts ---"
        
        # Kill interfering processes
        echo "Stopping interfering services..."
        systemctl stop NetworkManager 2>/dev/null || true
        systemctl stop wpa_supplicant 2>/dev/null || true
        killall wpa_supplicant 2>/dev/null || true
        sleep 1
        
        # Reset interface completely
        echo "Resetting interface..."
        ip link set $INTERFACE down 2>/dev/null || true
        sleep 2
        
        # Try different approaches based on attempt
        case $attempt in
            1)
                echo "Method 1: Using iw commands..."
                iw dev $INTERFACE set type monitor 2>/dev/null || true
                ;;
            2)
                echo "Method 2: Using iwconfig + iw hybrid..."
                iwconfig $INTERFACE mode monitor 2>/dev/null || true
                iw dev $INTERFACE set type monitor 2>/dev/null || true
                ;;
        esac
        
        sleep 2
        
        # Bring interface up
        echo "Bringing interface up..."
        ip link set $INTERFACE up
        sleep 2
        
        # Set channel
        echo "Setting channel $CHANNEL..."
        iw dev $INTERFACE set channel $CHANNEL 2>/dev/null || true
        iwconfig $INTERFACE channel $CHANNEL 2>/dev/null || true
        sleep 1
        
        # Disable power management
        echo "Disabling power management..."
        iw dev $INTERFACE set power_save off 2>/dev/null || true
        iwconfig $INTERFACE power off 2>/dev/null || true
        
        # Check if it worked
        echo "Verifying setup..."
        if iwconfig $INTERFACE 2>/dev/null | grep -q "Mode:Monitor"; then
            if ip link show $INTERFACE | grep -q "UP"; then
                echo "✓ Monitor mode setup successful on attempt $attempt!"
                iwconfig $INTERFACE | grep -E "Mode:|Frequency:"
                iw dev $INTERFACE info | grep -E "type|channel"
                echo ""
                echo "Testing packet reception..."
                return 0
            fi
        fi
        echo "✗ Attempt $attempt failed"
        ((attempt++))
        sleep 2
    done
    
    echo "❌ Failed to setup monitor mode after $max_attempts attempts"
    return 1
}

# Main execution
setup_monitor_mode

if [ $? -eq 0 ]; then
    echo ""
    echo "🎉 Monitor mode is ready!"
    echo "You can now run: sudo python3 simple_test_monitor.py $INTERFACE"
else
    echo ""
    echo "💥 Monitor mode setup failed!"
    echo "Try running: sudo modprobe -r <wifi_driver> && sudo modprobe <wifi_driver>"
    echo "Or reboot the system and try again."
    exit 1
fi
