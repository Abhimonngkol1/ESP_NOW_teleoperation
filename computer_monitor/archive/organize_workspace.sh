#!/bin/bash
# Organize workspace into logical directories
# Run this from /mnt/hgfs/bilateral_teleop/computer_monitor

set -e

echo "========================================================================"
echo "Workspace Organization Script"
echo "========================================================================"
echo ""

BASE_DIR="/mnt/hgfs/bilateral_teleop/computer_monitor"
cd "$BASE_DIR"

# Create directory structure
echo "📁 Creating directory structure..."

mkdir -p archive/old_docs
mkdir -p archive/old_logs
mkdir -p c_implementation/docs
mkdir -p c_implementation/tests
mkdir -p c_implementation/build
mkdir -p python_implementation/core
mkdir -p python_implementation/tests
mkdir -p python_implementation/utilities
mkdir -p docs/current
mkdir -p scripts
mkdir -p data/experiments
mkdir -p data/logs

echo "✅ Directories created"
echo ""

# Move C implementation files
echo "📦 Moving C implementation files..."

# Core C files
mv -v bilateral_teleop_full_c c_implementation/ 2>/dev/null || true
mv -v espnow_receiver c_implementation/ 2>/dev/null || true
mv -v bilateral_teleop_c.c c_implementation/ 2>/dev/null || true
mv -v libespnow_fast.so c_implementation/ 2>/dev/null || true

# C documentation
mv -v C_IMPLEMENTATION_SUMMARY.md c_implementation/docs/ 2>/dev/null || true
mv -v C_RECEIVER_GUIDE.md c_implementation/docs/ 2>/dev/null || true
mv -v FULL_C_IMPLEMENTATION_SUMMARY.md c_implementation/docs/ 2>/dev/null || true
mv -v README_FULL_C.md c_implementation/docs/ 2>/dev/null || true
mv -v PACKET_DECLINE_ANALYSIS.md c_implementation/docs/ 2>/dev/null || true

# C build scripts
mv -v Makefile_full_c c_implementation/Makefile 2>/dev/null || true
mv -v build.sh c_implementation/ 2>/dev/null || true
mv -v build_and_test.sh c_implementation/ 2>/dev/null || true
mv -v build_fast.sh c_implementation/ 2>/dev/null || true

# C test scripts
mv -v test_c_receiver.sh c_implementation/tests/ 2>/dev/null || true
mv -v test_fast_setup.py c_implementation/tests/ 2>/dev/null || true

echo "✅ C files moved"
echo ""

# Move Python implementation files
echo "📦 Moving Python implementation files..."

# Core Python modules
mv -v ESPythoNOW.py python_implementation/core/ 2>/dev/null || true
mv -v monitor_with_metrics.py python_implementation/core/ 2>/dev/null || true
mv -v monitor_fast_c.py python_implementation/core/ 2>/dev/null || true
mv -v monitor_logger_bridge.py python_implementation/core/ 2>/dev/null || true
mv -v research_data_logger.py python_implementation/core/ 2>/dev/null || true

# Python utilities
mv -v compare_architectures.py python_implementation/utilities/ 2>/dev/null || true
mv -v compare_control_configs.py python_implementation/utilities/ 2>/dev/null || true
mv -v compare_performance.py python_implementation/utilities/ 2>/dev/null || true
mv -v packet_loss_analyzer.py python_implementation/utilities/ 2>/dev/null || true
mv -v analyze_bilateral_logs.py python_implementation/utilities/ 2>/dev/null || true

# Python tests
mv -v diagnose_dual_esp.py python_implementation/tests/ 2>/dev/null || true
mv -v diagnose_espnow_packets.py python_implementation/tests/ 2>/dev/null || true
mv -v test_any_wifi.py python_implementation/tests/ 2>/dev/null || true
mv -v test_channel_scan.py python_implementation/tests/ 2>/dev/null || true
mv -v test_comprehensive.py python_implementation/tests/ 2>/dev/null || true
mv -v test_control_params.py python_implementation/tests/ 2>/dev/null || true
mv -v test_espnow_raw.py python_implementation/tests/ 2>/dev/null || true
mv -v test_struct_packing.py python_implementation/tests/ 2>/dev/null || true
mv -v test_with_tshark.py python_implementation/tests/ 2>/dev/null || true

# Keep detect_esp32_macs.py at root for easy access
# mv -v detect_esp32_macs.py scripts/ 2>/dev/null || true

echo "✅ Python files moved"
echo ""

# Move scripts
echo "📦 Moving scripts..."

mv -v prep.sh scripts/ 2>/dev/null || true
mv -v quickstart.sh scripts/ 2>/dev/null || true
mv -v quickstart_bilateral.sh scripts/ 2>/dev/null || true
mv -v reset_wifi_hard.sh scripts/ 2>/dev/null || true
mv -v test_dongle_hardware.sh scripts/ 2>/dev/null || true
mv -v test_system.sh scripts/ 2>/dev/null || true
mv -v START_RESEARCH_LOGGING.sh scripts/ 2>/dev/null || true

echo "✅ Scripts moved"
echo ""

# Move current documentation
echo "📦 Moving current documentation..."

mv -v command_file.md docs/current/ 2>/dev/null || true
mv -v QUICKSTART.md docs/current/ 2>/dev/null || true
mv -v QUICKSTART_CHECKLIST.md docs/current/ 2>/dev/null || true
mv -v FILE_INDEX.md docs/current/ 2>/dev/null || true
mv -v requirements.txt docs/current/ 2>/dev/null || true

echo "✅ Documentation moved"
echo ""

# Archive old documentation
echo "📦 Archiving old documentation..."

mv -v FAST_IMPLEMENTATION_README.md archive/old_docs/ 2>/dev/null || true
mv -v INTERMITTENT_ISSUES_GUIDE.md archive/old_docs/ 2>/dev/null || true
mv -v INTERMITTENT_QUICK_FIX.txt archive/old_docs/ 2>/dev/null || true
mv -v MIGRATION_SUMMARY.md archive/old_docs/ 2>/dev/null || true
mv -v OPTIMIZATION_ANALYSIS.md archive/old_docs/ 2>/dev/null || true
mv -v PERFORMANCE_FIX.md archive/old_docs/ 2>/dev/null || true
mv -v THREADING_ARCHITECTURE.md archive/old_docs/ 2>/dev/null || true
mv -v WIFI_MONITOR_TROUBLESHOOTING.md archive/old_docs/ 2>/dev/null || true
mv -v WIRESHARK_DEBUGGING.md archive/old_docs/ 2>/dev/null || true

echo "✅ Old docs archived"
echo ""

# Move log files
echo "📦 Moving log files..."

mv -v bilateral_log_*.csv data/logs/ 2>/dev/null || true

echo "✅ Logs moved"
echo ""

# Move experiment data
echo "📦 Moving experiment data..."

if [ -d "experiment_data" ]; then
    mv experiment_data/* data/experiments/ 2>/dev/null || true
    rmdir experiment_data 2>/dev/null || true
fi

echo "✅ Experiment data moved"
echo ""

# Create symlinks for frequently used files at root
echo "🔗 Creating convenience symlinks..."

ln -sf c_implementation/bilateral_teleop_full_c bilateral_teleop_full_c 2>/dev/null || true
ln -sf c_implementation/espnow_receiver espnow_receiver 2>/dev/null || true
ln -sf scripts/prep.sh prep.sh 2>/dev/null || true
ln -sf scripts/quickstart_bilateral.sh quickstart_bilateral.sh 2>/dev/null || true
ln -sf scripts/test_system.sh test_system.sh 2>/dev/null || true
ln -sf python_implementation/tests/diagnose_espnow_packets.py diagnose_espnow_packets.py 2>/dev/null || true
ln -sf python_implementation/core/monitor_with_metrics.py monitor_with_metrics.py 2>/dev/null || true
ln -sf docs/current/command_file.md command_file.md 2>/dev/null || true
ln -sf docs/current/requirements.txt requirements.txt 2>/dev/null || true

echo "✅ Symlinks created"
echo ""

# Create new organized README
cat > README.md << 'EOF'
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
EOF

echo "✅ README created"
echo ""

# Create index in each directory
cat > c_implementation/README.md << 'EOF'
# C Implementation

High-performance C-based bilateral teleoperation control system.

## Files

- `bilateral_teleop_full_c.c` - Main implementation (1300+ lines)
- `bilateral_teleop_full_c` - Compiled binary
- `espnow_receiver.c` - Packet receiver test utility
- `espnow_receiver` - Compiled receiver
- `espnow_fast.c` - Fast receiver shared library
- `libespnow_fast.so` - Compiled shared library

## Building

```bash
make                          # Build all
make bilateral_teleop_full_c  # Build main binary
make espnow_receiver          # Build test receiver
make clean                    # Clean build files
```

## Documentation

See `docs/` directory for detailed documentation.
EOF

cat > python_implementation/README.md << 'EOF'
# Python Implementation

Python-based control system for development, testing, and research.

## Directories

- `core/` - Core monitoring and control modules
- `utilities/` - Analysis and comparison tools  
- `tests/` - Test and diagnostic scripts

## Usage

```bash
# Core monitor
sudo python3 core/monitor_with_metrics.py

# Fast monitor (uses C library)
sudo python3 core/monitor_fast_c.py wlp1s0

# Research logging
sudo bash ../scripts/START_RESEARCH_LOGGING.sh
```

## Tools

- `utilities/analyze_bilateral_logs.py` - Log analysis
- `utilities/compare_performance.py` - Performance comparison
- `tests/diagnose_espnow_packets.py` - Packet diagnostics
EOF

cat > scripts/README.md << 'EOF'
# Scripts

Shell scripts for system setup and testing.

## Setup Scripts

- `prep.sh <interface> <channel>` - Configure WiFi interface in monitor mode
- `quickstart_bilateral.sh` - One-command bilateral control startup

## Test Scripts

- `test_system.sh` - Validate system setup
- `test_dongle_hardware.sh` - Test WiFi hardware reliability
- `test_c_receiver.sh` - Test C receiver

## Utilities

- `reset_wifi_hard.sh` - Reset WiFi interface (if hung)
- `START_RESEARCH_LOGGING.sh` - Start research data logging
EOF

echo "✅ Directory READMEs created"
echo ""

echo "========================================================================"
echo "✨ Organization Complete!"
echo "========================================================================"
echo ""
echo "New structure:"
echo "  📁 c_implementation/     - C code and binaries"
echo "  📁 python_implementation/ - Python code"
echo "  📁 scripts/              - Shell scripts"
echo "  📁 docs/                 - Documentation"
echo "  📁 data/                 - Logs and experiments"
echo "  📁 archive/              - Old/deprecated files"
echo ""
echo "Convenience symlinks created at root for frequently used files"
echo ""
echo "Next steps:"
echo "  1. Review the new README.md"
echo "  2. Test the system: bash scripts/test_system.sh"
echo "  3. Run bilateral control: sudo ./bilateral_teleop_full_c wlp1s0"
echo ""
