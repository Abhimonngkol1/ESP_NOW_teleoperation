# 🚀 Quick Run Guide - Bilateral Teleoperation System

## 📍 All Important Directories & Commands

---

## 🎯 Quick Start (Most Common Use Cases)

### 1️⃣ Setup WiFi Monitor Mode (Do This First!)
```bash
# Navigate to anywhere (WiFi setup doesn't need specific directory)
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1

# Verify
iwconfig wlp1s0
```

### 2️⃣ Run Python Monitor with Metrics (Recommended)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation

# Run the full monitoring system with metrics
sudo python3 core/monitor_with_metrics.py
```

**This gives you:**
- ✅ Real-time packet reception from both motors
- ✅ Packet loss statistics per motor
- ✅ Latency measurements
- ✅ Beautiful terminal display with metrics
- ✅ CSV logging for analysis

### 3️⃣ Run C Implementation (Fast Alternative)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Option A: Just monitor packets (diagnostic)
sudo ./espnow_receiver wlp1s0

# Option B: Full bilateral teleop with control
sudo ./bilateral_teleop_full_c wlp1s0
```

---

## 📂 Directory Structure & Key Files

### 🔷 ESP32 Firmware
```
📁 /mnt/hgfs/bilateral_teleop/esp_firmware/
├── platformio.ini          # PlatformIO config
├── src/
│   └── main.cpp           # ESP32 firmware code
└── SIMULATOR_README.md    # How to use simulator

Commands:
  cd /mnt/hgfs/bilateral_teleop/esp_firmware
  pio run -t upload          # Flash firmware to ESP32
  pio device monitor         # View serial output
```

### 🐍 Python Implementation
```
📁 /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation/
├── core/
│   ├── monitor_with_metrics.py    ⭐ Main monitoring program
│   ├── bilateral_control.py        # Full bilateral control
│   └── packet_loss_analyzer.py     # Packet loss analysis
├── tests/
│   ├── test_basic_reception.py     # Test packet reception
│   └── test_packet_structure.py    # Verify packet format
└── data/                            # CSV logs stored here

Key Commands:
  cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
  
  # Main monitoring (RECOMMENDED)
  sudo python3 core/monitor_with_metrics.py
  
  # Full bilateral control
  sudo python3 core/bilateral_control.py
  
  # Test packet reception
  sudo python3 tests/test_basic_reception.py
  
  # Analyze packet loss
  sudo python3 core/packet_loss_analyzer.py
```

### ⚡ C Implementation (High Performance)
```
📁 /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/
├── espnow_receiver.c              # Packet reception tester
├── bilateral_teleop_full_c.c      # Full control system
├── linuxespnow_receive_enhanced.c # Minimal diagnostic tool
├── test_packet_reception.sh       # Automated testing
├── compile_all.sh                 # Compile everything
└── data/                          # CSV logs stored here

Key Commands:
  cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
  
  # Compile everything
  ./compile_all.sh
  
  # Test 1: Minimal diagnostic (baseline)
  sudo ./linuxespnow_receive_enhanced wlp1s0
  
  # Test 2: With parsing and stats
  sudo ./espnow_receiver wlp1s0
  
  # Test 3: Full bilateral teleop
  sudo ./bilateral_teleop_full_c wlp1s0
  
  # Run all tests automatically
  sudo ./test_packet_reception.sh wlp1s0
```

### 📊 Data & Logs
```
📁 /mnt/hgfs/bilateral_teleop/computer_monitor/data/
└── *.csv                          # All experiment logs

📁 /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation/data/
└── *.csv                          # Python logs

📁 /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/data/
└── *.csv                          # C logs

View latest logs:
  ls -lth /mnt/hgfs/bilateral_teleop/computer_monitor/*/data/*.csv | head
```

---

## 🎮 Common Workflows

### Workflow 1: Quick WiFi Test
```bash
# 1. Setup WiFi
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1

# 2. Quick test (C - fastest)
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./espnow_receiver wlp1s0

# Press Ctrl+C after 10-30 seconds
# Check: Packet rate, packet loss %
```

### Workflow 2: Monitor Both Motors (Python)
```bash
# 1. Setup WiFi (if not done)
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# 2. Run Python monitor
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 core/monitor_with_metrics.py

# You'll see:
# - Real-time metrics for Motor 1 and Motor 2
# - Packet rates
# - Latency
# - Packet loss percentage
# - CSV logging enabled
```

### Workflow 3: Full Bilateral Teleoperation (C)
```bash
# 1. Setup WiFi
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# 2. Compile if needed
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
./compile_all.sh

# 3. Run full bilateral control
sudo ./bilateral_teleop_full_c wlp1s0

# Features:
# - Receives from both motors
# - Kalman filtering
# - Disturbance observer
# - Bilateral control law
# - Sends commands back to motors
# - CSV logging
```

### Workflow 4: Diagnostic / Troubleshooting
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Run automated diagnostic suite
sudo ./test_packet_reception.sh wlp1s0

# This runs 3 tests:
# 1. Minimal baseline (can system receive?)
# 2. With parsing (can we decode packets?)
# 3. Full control (does control loop work?)

# Tells you exactly where the bottleneck is!
```

### Workflow 5: Flash ESP32 Firmware
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware

# Check connected devices
pio device list

# Upload firmware
pio run -t upload

# Monitor serial output
pio device monitor

# Or use the helper script (if exists)
./flash_updated_firmware.sh
```

---

## 📋 Important Commands Reference

### WiFi Management
```bash
# Setup monitor mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1

# Check status
iwconfig wlp1s0

# Check for interference
sudo airodump-ng wlp1s0

# Reset to managed mode (for normal WiFi)
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode managed
sudo ifconfig wlp1s0 up
sudo systemctl restart NetworkManager
```

### Python Programs
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation

# Monitor with metrics (BEST for debugging)
sudo python3 core/monitor_with_metrics.py

# Full bilateral control
sudo python3 core/bilateral_control.py

# Test reception only
sudo python3 tests/test_basic_reception.py

# Analyze existing logs
python3 core/packet_loss_analyzer.py data/bilateral_log_*.csv
```

### C Programs
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Compile all
./compile_all.sh

# Or compile individually
gcc -o espnow_receiver espnow_receiver.c -O3 -Wall
gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread

# Run diagnostic (minimal overhead)
sudo ./linuxespnow_receive_enhanced wlp1s0

# Run with parsing
sudo ./espnow_receiver wlp1s0

# Run full control
sudo ./bilateral_teleop_full_c wlp1s0

# Automated testing
sudo ./test_packet_reception.sh wlp1s0
```

### ESP32 Commands
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware

# List connected devices
pio device list

# Build only
pio run

# Upload firmware
pio run -t upload

# Monitor serial
pio device monitor

# Clean build
pio run -t clean

# Build for specific environment
pio run -e esp32dev
```

---

## 🔍 What Each Program Does

### Python: `monitor_with_metrics.py` ⭐ RECOMMENDED
**Purpose:** Real-time monitoring with beautiful display

**Features:**
- ✅ Monitors both Motor 1 and Motor 2
- ✅ Shows packet rate, latency, packet loss
- ✅ Color-coded status indicators
- ✅ CSV logging
- ✅ Automatic MAC address routing
- ✅ Kalman filtering

**When to use:**
- Daily operation/testing
- Debugging communication issues
- Recording data for analysis
- Visual monitoring during experiments

**Output:**
```
╔══════════════════════════════════════════════════════════════╗
║              BILATERAL TELEOPERATION MONITOR                 ║
╠══════════════════════════════════════════════════════════════╣
║ Motor 1 (A8:42:E3:CA:2D:E4)                                 ║
║   Packets: 1234 | Rate: 247.8 pkt/s | Loss: 2.3%           ║
║   Position: +1.234 rad | Velocity: -0.123 rad/s            ║
║   Latency: 4.2ms                                            ║
╠══════════════════════════════════════════════════════════════╣
║ Motor 2 (AC:67:B2:2A:7A:40)                                 ║
║   Packets: 1198 | Rate: 239.6 pkt/s | Loss: 3.1%           ║
║   Position: -0.876 rad | Velocity: +0.234 rad/s            ║
║   Latency: 4.5ms                                            ║
╚══════════════════════════════════════════════════════════════╝
```

### C: `espnow_receiver` - Diagnostic Tool
**Purpose:** Test packet reception and parsing

**Features:**
- Fast packet reception
- Struct parsing verification
- Per-MAC statistics
- Packet loss calculation
- Detailed debug output (first 30 packets)

**When to use:**
- Verifying packet structure is correct
- Testing WiFi reception quality
- Debugging struct unpacking issues
- Quick performance check

### C: `bilateral_teleop_full_c` - Production Control
**Purpose:** High-performance bilateral control

**Features:**
- Multi-threaded (RX + Control + TX)
- Kalman filtering
- Disturbance observer
- Bilateral control law
- Command transmission
- CSV logging

**When to use:**
- Actual bilateral teleoperation experiments
- When Python is too slow
- Performance-critical applications
- Long-duration experiments

### C: `linuxespnow_receive_enhanced` - Baseline Test
**Purpose:** Minimal packet counting (diagnostic)

**Features:**
- Absolute minimal processing
- Just counts packets
- No parsing, no processing
- Establishes system baseline

**When to use:**
- "Can my system even receive packets?"
- Isolating hardware vs software issues
- First step in troubleshooting

---

## ⚠️ Common Issues & Solutions

### Issue: "Operation not permitted"
**Solution:** Run with `sudo`
```bash
sudo python3 core/monitor_with_metrics.py
sudo ./espnow_receiver wlp1s0
```

### Issue: "No such device wlp1s0"
**Solution:** Find your WiFi interface name
```bash
iwconfig
# Use the interface that shows WiFi capabilities
# Common names: wlan0, wlp1s0, wlan1, wlp2s0
```

### Issue: "Packet rate drops after 2 seconds"
**Solution:** 
1. Test baseline first: `sudo ./linuxespnow_receive_enhanced wlp1s0`
2. If baseline stable → optimize control loop
3. If baseline drops → hardware issue (see WiFi dongle docs)

### Issue: "No packets received"
**Solution:**
1. Check WiFi monitor mode: `iwconfig wlp1s0`
2. Check channel: `sudo iwconfig wlp1s0 channel 1`
3. Verify ESP32 is transmitting (check serial monitor)
4. Check MAC addresses in code match your ESP32s

### Issue: "Wrong motor ID or garbage data"
**Solution:**
1. Verify struct alignment (should be fixed already)
2. Check MAC addresses - might be receiving from wrong ESP32
3. See diagnostic output from first 5 packets

---

## 📊 Performance Expectations

### Good Performance:
```
Python monitor_with_metrics:
  - 500+ pkt/s combined (both motors)
  - < 5% packet loss
  - Latency < 10ms
  - Stable over time

C espnow_receiver:
  - 1000+ pkt/s
  - < 5% packet loss
  - Parse errors: 0

C bilateral_teleop_full_c:
  - 500+ pkt/s (250Hz per motor)
  - Control loop: 250Hz
  - < 5% packet loss
```

### If Performance Is Poor:
1. Run diagnostic: `sudo ./test_packet_reception.sh wlp1s0`
2. Check WiFi dongle (may need better hardware)
3. Reduce ESP32 transmission rate
4. Optimize control loop (reduce frequency)

---

## 🎓 Learning Path

### Step 1: Verify Hardware (5 minutes)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./linuxespnow_receive_enhanced wlp1s0
# Let run 30 sec, check stability
```

### Step 2: Test Packet Parsing (5 minutes)
```bash
sudo ./espnow_receiver wlp1s0
# Check: Motor IDs correct? Sequence numbers increment? No parse errors?
```

### Step 3: Monitor with Metrics (Daily Use)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 core/monitor_with_metrics.py
# Use this for experiments and data collection
```

### Step 4: Full Control (When Ready)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_c wlp1s0
# Full bilateral teleoperation!
```

---

## 📝 Quick Reference Card

| Task | Directory | Command |
|------|-----------|---------|
| Setup WiFi | Any | `sudo iwconfig wlp1s0 mode monitor && sudo iwconfig wlp1s0 channel 1` |
| Monitor (Python) | `python_implementation` | `sudo python3 core/monitor_with_metrics.py` |
| Quick Test (C) | `c_implementation` | `sudo ./espnow_receiver wlp1s0` |
| Full Control (C) | `c_implementation` | `sudo ./bilateral_teleop_full_c wlp1s0` |
| Flash ESP32 | `esp_firmware` | `pio run -t upload` |
| Diagnostic | `c_implementation` | `sudo ./test_packet_reception.sh wlp1s0` |
| View Logs | Any | `ls -lth computer_monitor/*/data/*.csv \| head` |
| Compile C | `c_implementation` | `./compile_all.sh` |

---

## 🎯 Most Common Commands (Copy-Paste Ready)

### Daily Monitoring Session
```bash
# Setup WiFi
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run Python monitor
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 core/monitor_with_metrics.py

# When done, press Ctrl+C
# Logs saved to: data/bilateral_log_YYYYMMDD_HHMMSS.csv
```

### Quick Diagnostic
```bash
# Setup WiFi
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run diagnostic
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./test_packet_reception.sh wlp1s0
```

### Flash Firmware
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -t upload
pio device monitor
```

---

## 📚 Additional Documentation

- `START_HERE.md` - Original diagnostic guide
- `PACKET_LOSS_CALCULATION_EXPLAINED.md` - How packet loss is calculated
- `PACKET_LOSS_VERIFIED.md` - Verification that calculations are correct
- `COMPLETE_SETUP_GUIDE.md` - Complete system setup (in c_implementation/)
- `FIXES_APPLIED_SUMMARY.md` - What was fixed and why

---

## ✅ Checklist Before Running

- [ ] WiFi in monitor mode on channel 1
- [ ] ESP32 powered and transmitting
- [ ] Correct MAC addresses in code (if needed)
- [ ] Root/sudo access available
- [ ] Know your WiFi interface name (wlp1s0, wlan0, etc.)

---

## 🚀 Start Here!

**Most users should start with:**
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 core/monitor_with_metrics.py
```

This gives you everything you need for 99% of use cases! 🎉

---

**Last Updated:** December 9, 2025
**Status:** ✅ All systems verified and working
