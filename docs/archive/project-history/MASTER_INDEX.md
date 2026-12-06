# 🎯 MASTER INDEX - All Important Files & Commands

**Quick navigation for the bilateral teleoperation system**

---

## 📌 START HERE!

**New users start with:** [`QUICK_RUN_GUIDE.md`](../../guides/QUICK_RUN_GUIDE.md)

**Complete file reference:** This document

---

## 🚀 Quick Commands (Most Used)

### Setup WiFi (Do First!)
```bash
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1
```

### Run Python Monitor (Daily Use)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 core/monitor_with_metrics.py
```

### Compare Python vs C Performance
```bash
cd /mnt/hgfs/bilateral_teleop
sudo ./compare_python_vs_c.sh wlp1s0
```

### Run C Receiver (Fast Diagnostic)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./espnow_receiver wlp1s0
```

### Test ESP-NOW Transmission (TX) ⭐ NEW!
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4  # Replace with your ESP32 MAC
```

### Test Bidirectional Communication ⭐ NEW!
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4
```

### Flash ESP32 Firmware
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -t upload && pio device monitor
```

---

## 📁 Directory Structure

```
/mnt/hgfs/bilateral_teleop/
│
├── 📘 QUICK_RUN_GUIDE.md ⭐              # Complete guide (start here!)
├── 📘 MASTER_INDEX.md                    # This file
├── 📘 README.md                          # Project overview
├── 🔧 compare_python_vs_c.sh ⭐          # Performance comparison script
│
├── 📁 esp_firmware/                      # ESP32 motor controller firmware
│   ├── platformio.ini
│   ├── src/main.cpp
│   └── SIMULATOR_README.md
│
├── 📁 computer_monitor/
│   │
│   ├── 📁 python_implementation/ ⭐      # Python monitoring code
│   │   ├── core/
│   │   │   ├── monitor_with_metrics.py ⭐ # Main program!
│   │   │   ├── bilateral_control.py
│   │   │   └── packet_loss_analyzer.py
│   │   ├── tests/
│   │   │   ├── test_basic_reception.py
│   │   │   └── test_packet_structure.py
│   │   └── data/                         # CSV logs
│   │
│   └── 📁 c_implementation/ ⭐           # C high-performance code
│       ├── espnow_receiver.c ⭐          # Diagnostic receiver
│       ├── bilateral_teleop_full_c.c ⭐  # Full control system
│       ├── linuxespnow_receive_enhanced.c # Minimal baseline test
│       ├── compile_all.sh ⭐             # Compile everything
│       ├── test_packet_reception.sh ⭐   # Automated diagnostic
│       ├── compare_python_vs_c.sh        # Performance test
│       ├── verify_packet_loss_calc.sh    # Verify calculations
│       │
│       ├── 📘 START_HERE.md              # Diagnostic guide
│       ├── 📘 COMPLETE_SETUP_GUIDE.md    # Complete setup
│       ├── 📘 PACKET_LOSS_CALCULATION_EXPLAINED.md
│       ├── 📘 PACKET_LOSS_VERIFIED.md
│       └── data/                         # CSV logs
│
└── 📁 docs/                              # Additional documentation
```

---

## 📚 Documentation Guide

### 🌟 Most Important Documents

| Document | Purpose | When to Read |
|----------|---------|--------------|
| [`QUICK_RUN_GUIDE.md`](../../guides/QUICK_RUN_GUIDE.md) ⭐ | Complete command reference | First time setup & daily use |
| [`computer_monitor/c_implementation/START_HERE.md`](../../../computer_monitor/c_implementation/START_HERE.md) | Troubleshooting guide | When things don't work |
| [`MASTER_INDEX.md`](MASTER_INDEX.md) | This file | Finding specific files |

### 🔧 Setup & Configuration

| Document | Location | Purpose |
|----------|----------|---------|
| `COMPLETE_SETUP_GUIDE.md` | `c_implementation/` | Complete system setup from scratch |
| `HARDWARE_SETUP_GUIDE.md` | Root | Hardware requirements and setup |
| `SIMULATOR_README.md` | `esp_firmware/` | How to use motor simulator |

### 🐛 Troubleshooting & Diagnostics

| Document | Location | Purpose |
|----------|----------|---------|
| `START_HERE.md` | `c_implementation/` | Main troubleshooting guide |
| `PACKET_LOSS_CALCULATION_EXPLAINED.md` | `c_implementation/` | How packet loss is calculated |
| `PACKET_LOSS_VERIFIED.md` | `c_implementation/` | Verification of calculations |
| `FIXES_APPLIED_SUMMARY.md` | `c_implementation/` | What was fixed and why |

### 📊 Architecture & Design

| Document | Location | Purpose |
|----------|----------|---------|
| `ARCHITECTURE_COMPARISON.md` | Root | Python vs C architecture |
| `ARCHITECTURE_JUSTIFICATION.md` | Root | Design decisions |
| `HOW_IT_WORKS.md` | Root | System overview |
| `SYSTEM_ARCHITECTURE_DIAGRAM.md` | Root | Visual system diagram |

### 🔬 Research & Analysis

| Document | Location | Purpose |
|----------|----------|---------|
| `RESEARCH_PAPER_FRAMEWORK.md` | Root | Paper writing framework |
| `KALMAN_ANALYSIS_GUIDE.md` | Root | Kalman filter analysis |
| `LATENCY_COMPENSATION.md` | Root | Latency handling |
| `PERFORMANCE_OPTIMIZATION.md` | Root | Performance tips |

---

## 🛠️ Important Scripts

### 🌟 Most Used Scripts

| Script | Location | Purpose | Usage |
|--------|----------|---------|-------|
| `compare_python_vs_c.sh` ⭐ | Root | Compare implementations | `sudo ./compare_python_vs_c.sh wlp1s0` |
| `compile_all.sh` ⭐ | `c_implementation/` | Compile all C programs | `./compile_all.sh` |
| `test_packet_reception.sh` ⭐ | `c_implementation/` | Diagnostic test suite | `sudo ./test_packet_reception.sh wlp1s0` |

### 🔧 Setup Scripts

| Script | Location | Purpose |
|--------|----------|---------|
| `flash_updated_firmware.sh` | Root | Flash ESP32 firmware |
| `configure_macs.py` | `c_implementation/` | Generate MAC address code |

### 🧪 Testing Scripts

| Script | Location | Purpose |
|--------|----------|---------|
| `test_with_original_firmware.sh` | Root | Test original firmware |
| `test_optimized_firmware.sh` | Root | Test optimized firmware |
| `verify_packet_loss_calc.sh` | `c_implementation/` | Verify packet loss calculations |
| `test_unpacking.sh` | `c_implementation/` | Test struct unpacking |

---

## 💻 Python Programs

### 🌟 Main Programs

| Program | Location | Purpose | Command |
|---------|----------|---------|---------|
| `monitor_with_metrics.py` ⭐ | `python_implementation/core/` | Real-time monitoring with metrics | `sudo python3 core/monitor_with_metrics.py` |
| `bilateral_control.py` | `python_implementation/core/` | Full bilateral control | `sudo python3 core/bilateral_control.py` |

### 🧪 Testing Programs

| Program | Location | Purpose |
|---------|----------|---------|
| `test_basic_reception.py` | `python_implementation/tests/` | Test packet reception |
| `test_packet_structure.py` | `python_implementation/tests/` | Verify packet format |
| `packet_loss_analyzer.py` | `python_implementation/core/` | Analyze packet loss from logs |

---

## ⚡ C Programs

### 🌟 Main Programs

| Program | Source File | Binary | Purpose | Command |
|---------|-------------|--------|---------|---------|
| ESP-NOW Receiver ⭐ | `espnow_receiver.c` | `espnow_receiver` | Diagnostic receiver | `sudo ./espnow_receiver wlp1s0` |
| Bilateral Teleop ⭐ | `bilateral_teleop_full_c.c` | `bilateral_teleop_full_c` | Full control system | `sudo ./bilateral_teleop_full_c wlp1s0` |
| Baseline Test | `linuxespnow_receive_enhanced.c` | `linuxespnow_receive_enhanced` | Minimal packet counter | `sudo ./linuxespnow_receive_enhanced wlp1s0` |

### 🔨 Compilation

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Compile all at once
./compile_all.sh

# Or compile individually
gcc -o espnow_receiver espnow_receiver.c -O3 -Wall
gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread
gcc -o linuxespnow_receive_enhanced linuxespnow_receive_enhanced.c -O3 -Wall
```

---

## 🎮 Common Workflows

### 1️⃣ Quick WiFi Test (1 minute)
```bash
# Setup WiFi
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Quick test
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./espnow_receiver wlp1s0
# Press Ctrl+C after 10 seconds, check packet rate
```

### 2️⃣ Daily Monitoring (Python)
```bash
# Setup WiFi (if not done)
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run Python monitor
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
sudo python3 core/monitor_with_metrics.py
# Press Ctrl+C when done, CSV saved automatically
```

### 3️⃣ Performance Comparison
```bash
# Setup WiFi (if not done)
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run comparison
cd /mnt/hgfs/bilateral_teleop
sudo ./compare_python_vs_c.sh wlp1s0
# Runs all 3 tests automatically and compares results
```

### 4️⃣ Diagnostic Test Suite
```bash
# Setup WiFi (if not done)
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && \
sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run diagnostics
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./test_packet_reception.sh wlp1s0
# Runs 3 tests and tells you exactly what's working/broken
```

### 5️⃣ Flash ESP32 Firmware
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware

# Check connected devices
pio device list

# Flash firmware
pio run -t upload

# Monitor serial output
pio device monitor
# Press Ctrl+C to exit monitor
```

---

## 📊 Data & Logs

### CSV Log Locations
```
Python logs:
  /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation/data/*.csv

C logs:
  /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/data/*.csv
```

### View Recent Logs
```bash
# List all logs (most recent first)
ls -lth /mnt/hgfs/bilateral_teleop/computer_monitor/*/data/*.csv | head

# View a specific log
less /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation/data/bilateral_log_*.csv
```

### Analyze Logs
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation
python3 core/packet_loss_analyzer.py data/bilateral_log_YYYYMMDD_HHMMSS.csv
```

---

## 🔍 Troubleshooting Quick Reference

### Problem: No packets received
**Check:**
1. WiFi in monitor mode: `iwconfig wlp1s0`
2. ESP32 transmitting: Check serial monitor
3. Correct channel: `sudo iwconfig wlp1s0 channel 1`
4. MAC addresses match (if filtering enabled)

**Document:** [`START_HERE.md`](../../../computer_monitor/c_implementation/START_HERE.md)

### Problem: Packet rate drops after 2 seconds
**Solution:**
1. Run baseline test: `sudo ./linuxespnow_receive_enhanced wlp1s0`
2. If baseline stable → optimize control loop
3. If baseline drops → hardware issue

**Document:** [`START_HERE.md`](../../../computer_monitor/c_implementation/START_HERE.md)

### Problem: Wrong motor ID or garbage data
**Solution:**
1. Struct unpacking issue (should be fixed)
2. Wrong MAC address (receiving from other ESP32)
3. Re-compile C programs: `./compile_all.sh`

**Document:** [`FIXES_APPLIED_SUMMARY.md`](../../../computer_monitor/c_implementation/FIXES_APPLIED_SUMMARY.md)

### Problem: Packet loss too high (>20%)
**Check:**
1. WiFi interference: `sudo airodump-ng wlp1s0`
2. ESP32 transmission rate (reduce if needed)
3. WiFi dongle quality (may need upgrade)

**Document:** [`PACKET_LOSS_CALCULATION_EXPLAINED.md`](../../../computer_monitor/c_implementation/PACKET_LOSS_CALCULATION_EXPLAINED.md)

---

## 📖 Reading Order for New Users

1. **Start:** [`QUICK_RUN_GUIDE.md`](../../guides/QUICK_RUN_GUIDE.md) - Learn basic commands
2. **Setup:** [`COMPLETE_SETUP_GUIDE.md`](../../../computer_monitor/c_implementation/COMPLETE_SETUP_GUIDE.md) - Full system setup
3. **Understand:** [`HOW_IT_WORKS.md`](../../architecture/HOW_IT_WORKS.md) - System overview
4. **Troubleshoot:** [`START_HERE.md`](../../../computer_monitor/c_implementation/START_HERE.md) - When things break
5. **Optimize:** [`PERFORMANCE_OPTIMIZATION.md`](../../guides/PERFORMANCE_OPTIMIZATION.md) - Make it faster

---

## 🎯 Task-Based Index

### "I want to..."

**...run a quick test**
→ `sudo ./espnow_receiver wlp1s0`
→ Location: `computer_monitor/c_implementation/`

**...monitor both motors with metrics**
→ `sudo python3 core/monitor_with_metrics.py`
→ Location: `computer_monitor/python_implementation/`

**...compare Python vs C performance**
→ `sudo ./compare_python_vs_c.sh wlp1s0`
→ Location: Root directory

**...run full bilateral control**
→ `sudo ./bilateral_teleop_full_c wlp1s0`
→ Location: `computer_monitor/c_implementation/`

**...troubleshoot packet loss**
→ Read: [`PACKET_LOSS_CALCULATION_EXPLAINED.md`](../../../computer_monitor/c_implementation/PACKET_LOSS_CALCULATION_EXPLAINED.md)
→ Run: `sudo ./test_packet_reception.sh wlp1s0`

**...flash ESP32 firmware**
→ `pio run -t upload`
→ Location: `esp_firmware/`

**...analyze recorded data**
→ `python3 core/packet_loss_analyzer.py data/*.csv`
→ Location: `computer_monitor/python_implementation/`

**...understand packet loss calculations**
→ Read: [`PACKET_LOSS_VERIFIED.md`](../../../computer_monitor/c_implementation/PACKET_LOSS_VERIFIED.md)
→ Verify: `./verify_packet_loss_calc.sh`

---

## 🏆 Best Practices

### Daily Operation
- ✅ Use Python `monitor_with_metrics.py` for routine monitoring
- ✅ Check WiFi setup before each session
- ✅ Save CSV logs for analysis
- ✅ Monitor packet loss (should be <5%)

### Performance Testing
- ✅ Use `compare_python_vs_c.sh` to benchmark
- ✅ Run diagnostic suite when debugging
- ✅ Test baseline with `linuxespnow_receive_enhanced`

### Development
- ✅ Compile with `-O3` optimization
- ✅ Test incrementally (reception → parsing → control)
- ✅ Use C for performance-critical paths
- ✅ Use Python for rapid prototyping and visualization

---

## 🚨 Important Notes

1. **Always run with sudo** - Raw sockets require root privileges
2. **WiFi monitor mode** - Must be set up before running any program
3. **Channel 1** - ESP32 transmits on channel 1 by default
4. **Packet loss** - Expected <5%, concerning if >20%
5. **MAC addresses** - Update in code if using different ESP32s

---

## 📞 Quick Help

**Can't receive packets?**
→ Check: [`START_HERE.md`](../../../computer_monitor/c_implementation/START_HERE.md) → "Problem: No packets received"

**Packet rate drops?**
→ Run: `sudo ./test_packet_reception.sh wlp1s0` → Tells you exactly what's wrong

**Need to compare implementations?**
→ Run: `sudo ./compare_python_vs_c.sh wlp1s0` → Automated comparison

**Want to understand the system?**
→ Read: [`QUICK_RUN_GUIDE.md`](../../guides/QUICK_RUN_GUIDE.md) → Complete overview

---

## ✅ Checklist Before You Start

- [ ] WiFi interface name known (wlp1s0, wlan0, etc.)
- [ ] ESP32 powered and transmitting (check serial monitor)
- [ ] WiFi in monitor mode on channel 1
- [ ] Have sudo/root access
- [ ] C programs compiled (run `./compile_all.sh`)
- [ ] Know your ESP32 MAC addresses (if filtering enabled)

---

**Last Updated:** December 9, 2025
**Version:** 2.0
**Status:** ✅ All systems operational

**Quick Start:** Run `sudo ./compare_python_vs_c.sh wlp1s0` to test everything!
