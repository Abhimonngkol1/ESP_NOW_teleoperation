# Bilateral Teleoperation System

ESP-NOW based bilateral teleoperation control for GM8018 motors with ESP32.

## 🗂️ Directory Structure

```
bilateral_teleop/computer_monitor/
├── c_implementation/          # C-based control system (production)
│   ├── bilateral_teleop_full_c    # Main C binary (250Hz control)
│   ├── espnow_receiver            # C packet receiver test
│   ├── docs/                      # C implementation documentation
│   ├── tests/                     # C tests
│   └── Makefile                   # Build configuration
│
├── python_implementation/     # Python-based system (development/testing)
│   ├── core/                  # Core modules
│   │   ├── ESPythoNOW.py
│   │   ├── monitor_with_metrics.py
│   │   └── monitor_fast_c.py
│   ├── utilities/             # Analysis and comparison tools
│   └── tests/                 # Python test scripts
│
├── scripts/                   # Shell scripts
│   ├── prep.sh               # WiFi interface setup
│   ├── quickstart_bilateral.sh  # One-command startup
│   └── test_system.sh        # System validation
│
├── docs/                      # Documentation
│   └── current/
│       ├── command_file.md    # Command reference
│       ├── QUICKSTART.md      # Getting started
│       └── requirements.txt   # Python dependencies
│
├── data/                      # Data files
│   ├── logs/                 # CSV log files
│   └── experiments/          # Experiment data
│
└── archive/                   # Old/deprecated files
    ├── old_docs/
    └── old_logs/
```

## 🚀 Quick Start

### Option 1: Full C Implementation (Recommended)
```bash
# 1. Prepare WiFi interface
sudo bash scripts/prep.sh wlp1s0 1

# 2. Disable power management
sudo iwconfig wlp1s0 power off

# 3. Detect ESP32 MAC addresses
sudo python3 detect_esp32_macs.py wlp1s0

# 4. Update MAC addresses in c_implementation/bilateral_teleop_full_c.c
# (Copy the lines from detect output)

# 5. Recompile
cd c_implementation && make

# 6. Run
cd .. && sudo ./bilateral_teleop_full_c wlp1s0
```

### Option 2: Python Implementation
```bash
# 1. Prepare interface
sudo bash scripts/prep.sh wlp1s0 1

# 2. Run monitor
sudo python3 python_implementation/core/monitor_with_metrics.py
```

## 📋 Key Features

### C Implementation
- ✅ 250 Hz control loop
- ✅ Kalman filtering
- ✅ Disturbance observer
- ✅ Adaptive impedance control
- ✅ Contact detection
- ✅ CSV logging
- ✅ Debug visualization

### Python Implementation
- ✅ Prototyping and development
- ✅ Real-time plotting
- ✅ Research data logging
- ✅ Parameter tuning

## 🔧 System Requirements

- Ubuntu 24.04 (or similar)
- GCC 13.3+
- Python 3.12+
- WiFi adapter with monitor mode support
- ESP32 with ESP-NOW firmware

## 📚 Documentation

- [Command Reference](docs/current/command_file.md)
- [C Implementation Guide](c_implementation/docs/FULL_C_IMPLEMENTATION_SUMMARY.md)
- [Packet Decline Analysis](c_implementation/docs/PACKET_DECLINE_ANALYSIS.md)
- [Quick Start Guide](docs/current/QUICKSTART.md)

## 🐛 Troubleshooting

```bash
# Test system setup
bash scripts/test_system.sh

# Test WiFi reception
sudo python3 python_implementation/tests/test_any_wifi.py wlp1s0

# Diagnose ESP-NOW packets
sudo python3 diagnose_espnow_packets.py wlp1s0

# Test hardware
sudo bash scripts/test_dongle_hardware.sh wlp1s0 1
```

## 📊 Analysis Tools

```bash
# Analyze bilateral control logs
python3 python_implementation/utilities/analyze_bilateral_logs.py data/logs/bilateral_log_*.csv

# Compare control configurations
python3 python_implementation/utilities/compare_control_configs.py

# Analyze packet loss
python3 python_implementation/utilities/packet_loss_analyzer.py
```

## 🎯 Workflow

1. **Setup**: Run `scripts/prep.sh` to configure WiFi interface
2. **Test**: Run `diagnose_espnow_packets.py` to verify ESP32 communication
3. **Configure**: Update MAC addresses in C code
4. **Run**: Execute `bilateral_teleop_full_c` for bilateral control
5. **Analyze**: Use analysis tools to review performance

## 📝 Notes

- Root/sudo required for raw socket access
- WiFi power management should be disabled for stable operation
- Both ESP32s must be on the same WiFi channel as monitor interface
- MAC addresses must be configured for bilateral control

---

**For detailed instructions, see**: `docs/current/command_file.md`
