# Workspace Organization Guide

## 📋 Summary

This workspace contains a bilateral teleoperation system with both C and Python implementations. The organization script will create a clean, logical structure.

## 🎯 Organization Goals

1. **Separate concerns**: C code, Python code, scripts, docs, data
2. **Easy navigation**: Clear directory names and structure
3. **Maintain usability**: Symlinks at root for frequently used files
4. **Archive old files**: Keep deprecated docs but out of the way

## 📂 New Structure

```
bilateral_teleop/computer_monitor/
├── c_implementation/          # All C code and binaries
│   ├── bilateral_teleop_full_c.c
│   ├── bilateral_teleop_full_c (binary)
│   ├── espnow_receiver.c
│   ├── espnow_receiver (binary)
│   ├── espnow_fast.c
│   ├── libespnow_fast.so
│   ├── Makefile
│   ├── docs/                  # C-specific documentation
│   └── tests/                 # C-specific tests
│
├── python_implementation/     # All Python code
│   ├── core/                  # Core monitoring modules
│   ├── utilities/             # Analysis tools
│   └── tests/                 # Test scripts
│
├── scripts/                   # Shell scripts for setup/testing
│   ├── prep.sh
│   ├── quickstart_bilateral.sh
│   └── test_system.sh
│
├── docs/                      # Documentation
│   └── current/               # Active documentation
│
├── data/                      # Generated data
│   ├── logs/                  # CSV log files
│   └── experiments/           # Experiment data
│
├── archive/                   # Deprecated/old files
│   ├── old_docs/
│   └── old_logs/
│
├── README.md                  # Main documentation
└── [symlinks]                 # Convenience links to frequently used files
```

## 🔗 Convenience Symlinks

The following symlinks will be created at the root for easy access:

- `bilateral_teleop_full_c` → `c_implementation/bilateral_teleop_full_c`
- `espnow_receiver` → `c_implementation/espnow_receiver`
- `prep.sh` → `scripts/prep.sh`
- `quickstart_bilateral.sh` → `scripts/quickstart_bilateral.sh`
- `test_system.sh` → `scripts/test_system.sh`
- `diagnose_espnow_packets.py` → `python_implementation/tests/diagnose_espnow_packets.py`
- `monitor_with_metrics.py` → `python_implementation/core/monitor_with_metrics.py`
- `command_file.md` → `docs/current/command_file.md`
- `requirements.txt` → `docs/current/requirements.txt`

**This means your existing commands will still work!**

## ✅ Before Running

### 1. Preview Changes (Recommended)
```bash
bash preview_organization.sh
```

This shows you exactly what will be moved without actually moving anything.

### 2. Make Backup (Optional but Recommended)
```bash
cp -r /mnt/hgfs/bilateral_teleop/computer_monitor ~/backup_monitor_$(date +%Y%m%d)
```

### 3. Verify You're in the Right Directory
```bash
pwd
# Should show: /mnt/hgfs/bilateral_teleop/computer_monitor
```

## 🚀 Running the Organization

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
bash organize_workspace.sh
```

The script will:
1. Create new directory structure
2. Move files to appropriate locations
3. Create symlinks for convenience
4. Generate README files for each directory
5. Show a summary of what was done

## 📝 What Gets Moved

### C Implementation Files
- **Binaries**: `bilateral_teleop_full_c`, `espnow_receiver`, `libespnow_fast.so`
- **Source**: `bilateral_teleop_c.c`, `bilateral_teleop_full_c.c` (from subdirectory)
- **Build**: `Makefile_full_c`, `build*.sh` scripts
- **Docs**: C-specific documentation (SUMMARY, GUIDE, etc.)

### Python Implementation Files
- **Core**: Main monitoring modules
- **Utilities**: Analysis and comparison tools
- **Tests**: Diagnostic and test scripts

### Scripts
- **Setup**: `prep.sh`, WiFi configuration
- **Quickstart**: One-command startup scripts
- **Tests**: System validation scripts

### Documentation
- **Current**: Active documentation
- **Archive**: Old/deprecated documentation

### Data
- **Logs**: All `bilateral_log_*.csv` files
- **Experiments**: Data from `experiment_data/` directory

## 🔄 After Organization

Your workflow remains the same thanks to symlinks:

```bash
# These commands still work exactly as before:
sudo ./bilateral_teleop_full_c wlp1s0
sudo bash prep.sh wlp1s0 1
sudo bash quickstart_bilateral.sh
sudo python3 diagnose_espnow_packets.py wlp1s0
sudo python3 monitor_with_metrics.py
```

But now you can also navigate the organized structure:

```bash
# Work with C code
cd c_implementation
make
./bilateral_teleop_full_c wlp1s0

# Work with Python code
cd python_implementation/core
sudo python3 monitor_with_metrics.py

# Access documentation
cd docs/current
cat command_file.md

# Run scripts
cd scripts
sudo bash prep.sh wlp1s0 1
```

## 📖 New README Files

Each directory gets its own README explaining its contents and usage:

- `README.md` (root) - Main project documentation
- `c_implementation/README.md` - C implementation guide
- `python_implementation/README.md` - Python implementation guide
- `scripts/README.md` - Script documentation

## 🛡️ Safety Features

1. **Non-destructive**: Files are moved, not deleted
2. **Verbose output**: Shows every file being moved
3. **Error handling**: Continues even if some files are missing
4. **Symlinks**: Preserves existing workflow

## ⚠️ Important Notes

1. **Recompilation**: After organization, you may need to rebuild C binaries:
   ```bash
   cd c_implementation
   make clean
   make
   ```

2. **Path Updates**: If you have any custom scripts that use absolute paths, update them to use the symlinks or new paths.

3. **Git**: If using version control, review changes before committing.

## 🐛 Troubleshooting

### "File not found" errors
- Some files may already be in subdirectories (like `c_implementation/`)
- The script handles this gracefully with `|| true`

### Symlinks not working
- Ensure you're running from the correct directory
- Check with: `ls -la | grep "^l"`

### Want to undo?
If you made a backup:
```bash
rm -rf /mnt/hgfs/bilateral_teleop/computer_monitor
cp -r ~/backup_monitor /mnt/hgfs/bilateral_teleop/computer_monitor
```

## ✨ Benefits After Organization

1. **Clear separation**: C and Python code in separate directories
2. **Easy navigation**: Logical directory names
3. **Better documentation**: README in each directory
4. **Clean root**: Only symlinks and main README at root
5. **Archived old files**: Out of the way but not deleted
6. **Data management**: Logs and experiments organized

## 🎓 Best Practices Moving Forward

1. **C Development**: Work in `c_implementation/`, use Makefile
2. **Python Development**: Work in `python_implementation/`
3. **Scripts**: Add new scripts to `scripts/`
4. **Documentation**: Update files in `docs/current/`
5. **Logs**: Will auto-save to `data/logs/`
6. **Root directory**: Keep clean, use only for symlinks

---

**Ready to organize?** Run: `bash organize_workspace.sh`

**Want to preview first?** Run: `bash preview_organization.sh`
