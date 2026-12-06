# 📡 Manual WiFi Monitor Mode Setup

## Why Manual Setup?

The automatic WiFi mode switching was causing issues with USB dongles. You now need to manually set WiFi to monitor mode **before** running the raw socket test.

---

## 🚀 Quick Commands

### Before Raw Socket Test:
```bash
# Set WiFi to monitor mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1

# Verify it's in monitor mode
iwconfig wlp1s0
# Should show: Mode:Monitor

# Now run the test
sudo ./compare_architectures.sh rawsocket wlp1s0
```

### After Raw Socket Test:
```bash
# Reset WiFi to managed mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode managed
sudo ifconfig wlp1s0 up

# Verify it's back to managed mode
iwconfig wlp1s0
# Should show: Mode:Managed
```

---

## 📋 Complete Testing Workflow

### Step 1: Prepare WiFi
```bash
# Put WiFi in monitor mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1
```

### Step 2: Run Raw Socket Test
```bash
# Connect both motor ESP32s via USB
# Run the test
sudo ./compare_architectures.sh rawsocket wlp1s0

# Test will run for 60 seconds with countdown
# Results saved to /tmp/raw_socket_test.log
```

### Step 3: Reset WiFi
```bash
# Put WiFi back to managed mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode managed
sudo ifconfig wlp1s0 up
```

### Step 4: Change Hardware
```
- Disconnect motor ESP32s from USB
- Flash gateway firmware to spare ESP32
- Connect gateway ESP32 via USB
- Power motor ESP32s externally
```

### Step 5: Run Gateway Test
```bash
# No WiFi setup needed for gateway test
sudo ./compare_architectures.sh gateway /dev/ttyUSB1

# Test will run for 60 seconds with countdown
# Results saved to /tmp/gateway_test.log
```

### Step 6: Compare Results
```bash
sudo ./compare_architectures.sh compare
```

---

## 🔧 Troubleshooting

### WiFi Mode Won't Change
```bash
# Check if NetworkManager is interfering
sudo systemctl stop NetworkManager

# Now try setting monitor mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up

# Restart NetworkManager when done
sudo systemctl start NetworkManager
```

### Can't Find WiFi Interface
```bash
# List all WiFi interfaces
iwconfig

# or
ip link show

# Common names: wlp1s0, wlan0, wlx1cbfce582eb1
```

### Monitor Mode Not Showing
```bash
# Check current mode
iwconfig wlp1s0 | grep Mode

# Should show: Mode:Monitor
# If not, try killing processes using WiFi
sudo airmon-ng check kill
```

---

## 📝 One-Liner Scripts

### Quick Monitor Mode Setup:
```bash
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1 && echo "✅ Monitor mode active"
```

### Quick Managed Mode Reset:
```bash
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode managed && sudo ifconfig wlp1s0 up && echo "✅ Managed mode restored"
```

---

## ✅ Benefits of Manual Setup

1. **More reliable** - No automatic mode switching bugs
2. **More control** - You see exactly what's happening
3. **Easier debugging** - Can verify mode before and after
4. **Works with USB dongles** - No conflicts with dongle drivers

---

**Created:** December 11, 2025  
**Reason:** Automatic WiFi mode switching causing USB dongle issues  
**Solution:** Manual setup before test, manual reset after test
