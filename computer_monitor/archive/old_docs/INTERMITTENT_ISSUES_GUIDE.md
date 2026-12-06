# Diagnosing Intermittent Monitor Mode Issues

## The Problem
Your WiFi dongle in monitor mode **sometimes sees packets, sometimes doesn't**. This is a classic symptom of **hardware/driver reliability issues**.

---

## Is It Hardware or Software?

The key question: **Does Wireshark see packets when Python doesn't?**

### Scenario A: Wireshark sees packets, Python doesn't
→ **Software/filter problem** (good news! fixable)
- ESPythoNOW filter might be wrong
- Scapy might have bugs
- Packet parsing issue

### Scenario B: Wireshark sees NO packets
→ **Hardware/driver problem** (bad news - need new dongle)
- Dongle can't do monitor mode reliably
- Driver is buggy/unstable
- USB power issues

### Scenario C: Both Wireshark and Python intermittently fail
→ **Hardware problem** (definitely need new dongle)
- Dongle is unreliable
- Driver crashes periodically
- USB connection issues

---

## Diagnostic Workflow

### Step 1: Hardware Reliability Test (5 minutes)
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo bash test_dongle_hardware.sh wlp1s0 1
```

**This script will:**
- Run 5 consecutive packet capture tests
- Report PASS/FAIL for each attempt
- Identify intermittent failures
- Show driver and chipset info

**What to look for:**
- ✅ **5/5 PASS** → Hardware is reliable
- ⚠️ **3-4/5 PASS** → Intermittent hardware issues
- ❌ **0-2/5 PASS** → Hardware is unreliable

---

### Step 2: Wireshark Visual Inspection (2 minutes)

```bash
# Make sure interface is in monitor mode
sudo bash prep.sh wlp1s0 1

# Launch Wireshark
sudo wireshark -i wlp1s0 -k
```

**Watch for 30 seconds and check:**

1. **Do you see ANY packets?**
   - If NO → Hardware can't capture in monitor mode
   - If YES → Hardware works, proceed to step 3

2. **Is packet rate stable or fluctuating?**
   - Stable → Good hardware
   - Fluctuating (drops to 0 periodically) → Unreliable hardware

3. **Are there "Dropped" packets? (bottom status bar)**
   - Dropped: 0 → Good
   - Dropped: >0 → Hardware overwhelmed

4. **Apply ESP-NOW filter:**
   ```
   wlan.fc.type == 0 && wlan.fc.subtype == 13
   ```
   - See packets → ESP32s are transmitting
   - No packets → ESP32 or channel issue

---

### Step 3: Compare with Python (1 minute)

```bash
sudo python3 diagnose_espnow_packets.py wlp1s0
```

**Compare results with Wireshark:**

| Wireshark | Python | Diagnosis | Action |
|-----------|--------|-----------|--------|
| ✅ Works | ✅ Works | Everything OK! | Use system normally |
| ✅ Works | ❌ Fails | Python filter wrong | Debug ESPythoNOW |
| ❌ Fails | ❌ Fails | Hardware broken | Replace dongle |
| ⚠️ Intermittent | ⚠️ Intermittent | Hardware unreliable | Replace dongle |
| ⚠️ Intermittent | ❌ Fails | Python timing issue | Optimize Python |

---

### Step 4: Tshark Alternative (if no GUI available)

```bash
sudo python3 test_with_tshark.py wlp1s0 10
```

This provides command-line packet counting when Wireshark GUI isn't available.

---

## Common Hardware Issues

### 1. USB Power Problems (MOST COMMON!)
**Symptoms:**
- Works for 10-30 seconds, then stops
- Works after re-plug
- Works on some USB ports, not others

**Solutions:**
- Use USB 2.0 port instead of USB 3.0
- Use powered USB hub
- Try different USB cable
- Reduce USB device load

### 2. VMware/VirtualBox USB Passthrough Issues
**Symptoms:**
- Works on host OS, fails in VM
- Intermittent disconnects
- Slow packet capture

**Solutions:**
```bash
# VMware: Use USB Controller passthrough instead of USB device passthrough
# VirtualBox: Enable USB 2.0 or 3.0 controller (not 1.1)
# Both: Allocate more RAM/CPU to VM
```

### 3. Driver Instability
**Symptoms:**
- Random crashes
- Interface goes down
- Kernel errors in dmesg

**Check logs:**
```bash
dmesg | grep -i "usb\|wifi\|wlan" | tail -20
```

**Update drivers:**
```bash
sudo apt update
sudo apt upgrade
sudo reboot
```

### 4. Chipset Doesn't Support Monitor Mode Properly
**Symptoms:**
- Never works reliably
- Some packets missing
- High packet loss

**Solution:** Replace with known-good chipset (see below)

---

## WiFi Dongle Recommendations

### ⭐ BEST for Monitor Mode:
- **Alfa AWUS036NHA** (Atheros AR9271)
  - Driver: `ath9k_htc` (built into Linux kernel)
  - Cost: $30-40
  - Reliability: 99.9%
  
- **TP-Link TL-WN722N v1** (Atheros AR9271)
  - Driver: `ath9k_htc` (built into Linux kernel)
  - Cost: $15-25
  - ⚠️ **IMPORTANT:** Only v1 works! v2/v3 use different chipset

### ✅ GOOD:
- **Panda PAU09** (Ralink RT5572)
  - Driver: Built into kernel
  - Cost: $20-30
  - Reliability: 95%

### ❌ AVOID:
- **Realtek RTL8188EU/RTL8188FU**
  - Poor monitor mode support
  - Driver constantly updated (unstable)
  - Packet loss issues

- **Generic/No-name USB WiFi dongles**
  - Unknown chipsets
  - Poor driver support
  - Unreliable

---

## Quick Decision Tree

```
Run: sudo bash test_dongle_hardware.sh wlp1s0 1
          |
          v
   How many tests passed?
          |
    +-----+-----+
    |           |
  5/5         <3/5
  (Good)      (Bad)
    |           |
    v           v
  Wireshark   Replace
    Test      Dongle!
    |
    v
 See packets?
    |
  +-+-+
  |   |
 YES  NO
  |   |
  |   +-> Hardware issue
  |       Replace dongle
  |
  v
Python
 Test
  |
  v
Works?
  |
+-+-+
|   |
YES NO
|   |
|   +-> Filter issue
|       Debug ESPythoNOW
|
+-> Success! 🎉
```

---

## Files Created

1. **`test_dongle_hardware.sh`** - Comprehensive hardware test
   - Tests packet capture reliability
   - Identifies driver issues
   - Provides recommendations

2. **`WIRESHARK_DEBUGGING.md`** - Complete Wireshark guide
   - How to use Wireshark for debugging
   - Filter examples
   - Troubleshooting steps

3. **`test_with_tshark.py`** - Command-line packet counter
   - Alternative to Wireshark GUI
   - Quick packet rate check

---

## What to Do Now

### If your dongle is reliable (5/5 hardware tests pass):
```bash
# Continue with normal workflow
sudo bash prep.sh wlp1s0 1
sudo python3 diagnose_espnow_packets.py wlp1s0
```

### If your dongle is intermittent (3-4/5 tests pass):
```bash
# Try Wireshark to see if it's more reliable
sudo wireshark -i wlp1s0 -k

# If Wireshark works but Python doesn't:
#   → Python/Scapy issue
#   → Try reducing ESP32 transmission rate
#   → Consider C++ implementation

# If Wireshark also fails:
#   → Replace dongle
```

### If your dongle is broken (<3/5 tests pass):
```bash
# Stop wasting time debugging
# Order one of these:
#   - Alfa AWUS036NHA (best)
#   - TP-Link TL-WN722N v1 (cheap but good)
#   - Panda PAU09 (good alternative)
```

---

## Next Steps

1. **Run hardware test:**
   ```bash
   sudo bash test_dongle_hardware.sh wlp1s0 1
   ```

2. **If reliable → proceed:**
   ```bash
   sudo python3 diagnose_espnow_packets.py wlp1s0
   ```

3. **If unreliable → use Wireshark:**
   ```bash
   sudo wireshark -i wlp1s0 -k
   ```

4. **Report results:**
   - Hardware test: X/5 passed
   - Wireshark: Can/Cannot see packets
   - Python: Can/Cannot see packets
   - Next action: Debug software OR Replace hardware
