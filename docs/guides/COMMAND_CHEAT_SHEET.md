# 🎮 Command Cheat Sheet - Copy & Paste Ready

**Quick reference card for bilateral teleoperation system**

---

## 🚀 One-Line Quick Start

### Setup WiFi + Run Python Monitor (Most Common)
```bash
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1 && cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation && sudo python3 core/monitor_with_metrics.py
```

### Setup WiFi + Compare Python vs C
```bash
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1 && cd /mnt/hgfs/bilateral_teleop && sudo ./compare_python_vs_c.sh wlp1s0
```

---

## 📡 WiFi Setup (Do This First!)

### Standard Setup
```bash
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1
```
wlx1cbfce61c0f9 
wlx90de80d9d007
sudo ifconfig wlx1cbfce61c0f9 down
sudo iwconfig wlx1cbfce61c0f9  mode monitor
sudo ifconfig wlx1cbfce61c0f9  up
sudo iwconfig wlx1cbfce61c0f9 channel 1

sudo ifconfig wlx90de80d9d007 down
sudo iwconfig wlx90de80d9d007 mode monitor
sudo ifconfig wlx90de80d9d007 up
sudo iwconfig wlx90de80d9d007 channel 1
### One-Line Setup
```bash
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1
```

### Check Status
```bash
iwconfig wlp1s0
```

### Reset to Normal WiFi
```bash
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode managed && sudo ifconfig wlp1s0 up && sudo systemctl restart NetworkManager
```

---

## 🐍 Python Programs

### Monitor with Metrics ⭐ (Daily Use)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 core/monitor_with_metrics.py
```

### Test Basic Reception
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 tests/test_any_wifi.py wlp1s0
```

### Analyze Packet Loss from Log
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
python3 core/packet_loss_analyzer.py data/bilateral_log_*.csv
```

---

## ⚡ C Programs

### Compile All
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
./compile_all.sh
```

### ESP-NOW Receiver ⭐ (Diagnostic)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./espnow_receiver wlp1s0
```

### Full Bilateral Teleop (Production) ⭐
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_cv1 wlx90de80d9d007 
`cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_c wlp1s0



### Test ESP-NOW Transmission ⭐ NEW!
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4
```

### Test Bidirectional Communication ⭐ NEW!
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4
```

### Baseline Test (Minimal)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./linuxespnow_receive_enhanced wlp1s0
```

---

## 🧪 Testing & Diagnostics

### Compare Python vs C Performance ⭐
```bash
cd /mnt/hgfs/bilateral_teleop
sudo ./compare_python_vs_c.sh wlp1s0
```

### Diagnostic Test Suite
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./test_packet_reception.sh wlp1s0
```

### Verify Packet Loss Calculations
```bash
cd /mnt/hgfs/bilateral_teleop/computer_mo


## 🔧 ESP32 Firmware

### List Connected Devices
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio device list
```

### Flash Firmware
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -t upload
```

### Monitor Serial Output
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio device monitor
```

### Flash + Monitor (One Command)
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -t upload && pio device monitor
```

### Clean Build
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -t clean && pio run
```

---

## 📊 Data & Logs

### List All Logs (Most Recent First)
```bash
ls -lth /mnt/hgfs/bilateral_teleop/computer_monitor/*/data/*.csv | head
```

### View Python Logs
```bash
ls -lth /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation/data/*.csv
```

### View C Logs
```bash
ls -lth /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/data/*.csv
```

### View Latest Log
```bash
less $(ls -t /mnt/hgfs/bilateral_teleop/computer_monitor/*/data/*.csv | head -1)
```

### Count Lines in Log
```bash
wc -l $(ls -t /mnt/hgfs/bilateral_teleop/computer_monitor/*/data/*.csv | head -1)
```

---

## 🔍 Debugging

### Check WiFi Interface
```bash
iwconfig
```

### Check WiFi Status
```bash
iwconfig wlp1s0
```

### Check for Interference
```bash
sudo airodump-ng wlp1s0
```

### Check System Resources
```bash
htop
```

### Check for Errors
```bash
dmesg | tail -50
```

### Find WiFi Interface Name
```bash
ip link show | grep -E "wl|wlan"
```

---

## 🎯 Common Scenarios

### Scenario 1: Quick WiFi Test (30 seconds)
```bash
# Setup
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Test
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./espnow_receiver wlp1s0

# Wait 30 sec, press Ctrl+C, check packet rate and loss
```

### Scenario 2: Full Day Monitoring
```bash
# Setup
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Monitor
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation && sudo python3 core/monitor_with_metrics.py

# When done: Ctrl+C, find CSV in data/ directory
```

### Scenario 3: Performance Benchmark
```bash
# Setup
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run comparison
cd /mnt/hgfs/bilateral_teleop && sudo ./compare_python_vs_c.sh wlp1s0

# Results shown automatically
```

### Scenario 4: Troubleshooting Packet Loss
```bash
# Setup
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Diagnostic
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./test_packet_reception.sh wlp1s0

# Follow recommendations in output
```

### Scenario 5: Flash ESP32 and Test
```bash
# Flash
cd /mnt/hgfs/bilateral_teleop/esp_firmware && pio run -t upload

# Wait for upload to complete, then test
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./espnow_receiver wlp1s0
```

### Scenario 6: Test Bidirectional Communication ⭐ NEW!
```bash
# Setup
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run automated test (RX→TX→RX)
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4

# Check results: Should see packets in all 3 steps
```

### Scenario 7: Quick TX Test (Send One Command) ⭐ NEW!
```bash
# Setup
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Send test command
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4

# Check ESP32 serial output to confirm receipt
```

---

## 🎨 Useful Aliases (Optional)

Add these to your `~/.bashrc` for quick access:

```bash
# WiFi setup
alias wifi-monitor='sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1'
alias wifi-normal='sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode managed && sudo ifconfig wlp1s0 up && sudo systemctl restart NetworkManager'

# Bilateral teleop
alias bt-python='cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation && sudo python3 core/monitor_with_metrics.py'
alias bt-c='cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./espnow_receiver wlp1s0'
alias bt-full='cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./bilateral_teleop_full_c wlp1s0'
alias bt-compare='cd /mnt/hgfs/bilateral_teleop && sudo ./compare_python_vs_c.sh wlp1s0'

# ESP32
alias esp-flash='cd /mnt/hgfs/bilateral_teleop/esp_firmware && pio run -t upload'
alias esp-monitor='cd /mnt/hgfs/bilateral_teleop/esp_firmware && pio device monitor'

# Logs
alias bt-logs='ls -lth /mnt/hgfs/bilateral_teleop/computer_monitor/*/data/*.csv | head'
```

Then use like:
```bash
wifi-monitor
bt-python
```

---

## 📋 Pre-Flight Checklist

Before running any test, verify:

```bash
# 1. Check WiFi interface
iwconfig wlp1s0 | grep Mode
# Should show: Mode:Monitor

# 2. Check channel
iwconfig wlp1s0 | grep Frequency
# Should show: Channel 1

# 3. Check ESP32 (in separate terminal)
cd /mnt/hgfs/bilateral_teleop/esp_firmware && pio device monitor
# Should see packets being sent

# 4. Check C programs compiled
ls -lh /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/*.c | grep espnow_receiver
# Should show executable files
```

---

## ⚡ Performance Expectations

### Good Performance
```
Python monitor:       400-600 pkt/s combined (both motors)
C espnow_receiver:    800-1000 pkt/s
C bilateral_teleop:   500+ pkt/s (250Hz control loop)
Packet loss:          < 5%
Latency:              < 10ms
```

### Action Required If
```
Packet rate < 100 pkt/s     → Check ESP32, WiFi setup
Packet loss > 20%           → WiFi interference or dongle issue
Latency > 20ms              → System overload or network issue
Parse errors > 0            → Struct mismatch (should be fixed)
```

---

## 🚨 Emergency Commands

### Kill All Programs
```bash
# If programs hang or won't stop
sudo pkill -9 python3
sudo pkill -9 espnow_receiver
sudo pkill -9 bilateral_teleop_full_c
```

### Reset WiFi Completely
```bash
sudo systemctl restart NetworkManager
sudo rfkill unblock all
```

### Check What's Using WiFi Interface
```bash
sudo lsof | grep wlp1s0
```

---

## 📖 Documentation Quick Links

### General
- **Getting Started:** [`QUICK_RUN_GUIDE.md`](QUICK_RUN_GUIDE.md)
- **All Files:** [`MASTER_INDEX.md`](../archive/project-history/MASTER_INDEX.md)
- **Complete TX Solution:** [`TX_COMPLETE.md`](../archive/project-history/TX_COMPLETE.md) ⭐ NEW!

### C Implementation
- **Troubleshooting:** [`computer_monitor/c_implementation/START_HERE.md`](../../computer_monitor/c_implementation/START_HERE.md)
- **Packet Loss:** [`computer_monitor/c_implementation/PACKET_LOSS_CALCULATION_EXPLAINED.md`](../../computer_monitor/c_implementation/PACKET_LOSS_CALCULATION_EXPLAINED.md)
- **ESP-NOW TX Solution:** [`computer_monitor/c_implementation/ESPNOW_TX_SOLUTION.md`](../../computer_monitor/c_implementation/ESPNOW_TX_SOLUTION.md) ⭐ NEW!
- **Quick TX Test Guide:** [`computer_monitor/c_implementation/QUICK_TEST_TX.md`](../../computer_monitor/c_implementation/QUICK_TEST_TX.md) ⭐ NEW!

---

## ✅ Quick Test (1 Minute)

**Verify system is working:**

```bash
# 1. Setup WiFi (5 seconds)
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# 2. Quick test (30 seconds)
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo timeout 30 ./espnow_receiver wlp1s0

# 3. Check results
# - Should see packet rate > 100 pkt/s
# - Parse errors should be 0
# - Packet loss should be < 20%
```

If this works, your system is good! ✅

---

## 🎯 NEW: Test Packet Transmission (TX)

**Verify you can send commands to ESP32:**

```bash
# 1. Setup WiFi (if not done already)
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# 2. Send test command (replace MAC with your ESP32)
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation && sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4

# 3. Check ESP32 serial output
# Should see "Received ESP-NOW packet" message

# 4. Full bidirectional test
sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4
```

If ESP32 receives the command, bidirectional is working! ✅

**See [`TX_COMPLETE.md`](../archive/project-history/TX_COMPLETE.md) for full TX solution documentation**

---

**Last Updated:** December 9, 2025
**For:** Bilateral Teleoperation System
**Status:** ✅ Ready to use! (TX/RX both working)

**Most Common Commands:**
- **RX Test:** `sudo ./espnow_receiver wlp1s0`
- **TX Test:** `sudo ./test_espnow_tx wlp1s0 <ESP32_MAC>`
- **Performance:** `sudo ./compare_python_vs_c.sh wlp1s0`
