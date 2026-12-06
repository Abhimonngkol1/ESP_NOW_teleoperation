# Packet Reception Diagnostic Guide

## Quick Start

You're experiencing packet drops after ~2 seconds in `bilateral_teleop_full_c`. Let's diagnose if it's a **system issue** or **code issue**.

### Run the Diagnostic Suite

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Make sure everything is compiled
make clean && make all

# Run the diagnostic suite
sudo ./test_packet_reception.sh wlp1s0
```

This will run 3 tests in sequence and tell you exactly where the problem is.

---

## Manual Testing

If you prefer to test manually:

### Test 1: Baseline (Hardware Capability)

```bash
# Compile
gcc -O3 -Wall -o linuxespnow_receive_enhanced linuxespnow_receive_enhanced.c -lm -lpthread

# Run (let it run for at least 30 seconds)
sudo ./linuxespnow_receive_enhanced wlp1s0
```

**What to watch:**
- Does packet rate start high (e.g., 800-1000 pkt/s) then drop?
- Or does it stay constant?

**Interpretation:**
- ✅ **Constant rate** → WiFi hardware is fine, proceed to Test 2
- ❌ **Rate drops** → WiFi hardware/system issue (see Solutions below)

---

### Test 2: With Parsing

```bash
# Run
sudo ./espnow_receiver wlp1s0
```

**What to watch:**
- Does packet rate stay stable like Test 1?
- Any parse errors?

**Interpretation:**
- ✅ **Stable** → Parsing is fine, problem is in control loop
- ❌ **Drops** → Parsing overhead too high (check packet format)

---

### Test 3: Full System

```bash
# Run
sudo ./bilateral_teleop_full_c wlp1s0
```

**What to watch:**
- Packet rate over time
- Queue depth warnings
- Control loop timing

**Interpretation:**
- ❌ **Drops** → Control loop taking too long

---

## Understanding the Differences

### Processing Stages

```
linuxespnow_receive_enhanced:
  WiFi Card → Kernel → BPF Filter → Count packets
  ↑ TESTING THIS STAGE

espnow_receiver:
  WiFi Card → Kernel → BPF Filter → Parse packet → Extract MotorState
  ↑ TESTING THIS STAGE

bilateral_teleop_full_c:
  WiFi Card → Kernel → BPF Filter → Parse → Kalman Filter → 
  Control Loop → Send Commands → Log to CSV
  ↑ TESTING THIS STAGE
```

### Code Complexity

| Program | Lines of Code | Features | CPU Usage |
|---------|--------------|----------|-----------|
| linuxespnow_receive_enhanced | ~330 | Just receive & count | Very Low |
| espnow_receiver | ~357 | Receive + parse | Low |
| bilateral_teleop_full_c | ~1305 | Full control system | High |

---

## Common Issues and Solutions

### Issue 1: Test 1 Shows Drops (Hardware Problem)

**Symptoms:**
- Packet rate starts at 800+ pkt/s
- Drops to 200-300 pkt/s after a few seconds
- Even basic receiver shows drops

**Causes:**
1. WiFi dongle overheating/throttling
2. Channel interference
3. ESP32 transmission issues
4. Poor WiFi dongle quality

**Solutions:**
```bash
# Try different channel
sudo iwconfig wlp1s0 channel 6

# Check for interference
sudo airodump-ng wlp1s0

# Monitor WiFi interface stats
watch -n 1 'ifconfig wlp1s0 | grep -E "(RX|TX)"'

# Check system resources
htop  # Watch for high CPU/memory usage

# Try different WiFi dongle
# Some dongles have better monitor mode support
```

**Hardware recommendations:**
- Get a WiFi dongle with better monitor mode support
- Ensure adequate cooling/ventilation
- Use external powered USB hub if USB power is limited

---

### Issue 2: Test 2 Shows Drops (Parsing Problem)

**Symptoms:**
- Test 1 is stable
- Test 2 starts dropping packets
- Parse error count increases

**Causes:**
1. MotorState struct size mismatch
2. Packet format wrong
3. Parsing logic error

**Solutions:**
```bash
# Check MotorState size
# Should be 24 bytes (4+4+4+4+4+4)
# In ESP32 firmware and C code

# Print first packet in detail
# Look at byte layout

# Verify ESP32 is sending correct format
```

**Code check:**
- Verify `MotorState` struct in ESP32 matches C struct
- Check `__attribute__((packed))` is used
- Verify byte alignment

---

### Issue 3: Test 3 Shows Drops (Control Loop Problem)

**Symptoms:**
- Test 1 and 2 are stable
- Test 3 drops packets after a few seconds
- You see "Queue depth" warnings

**Causes:**
1. Control loop takes > 4ms per iteration
2. CSV logging blocks on disk I/O
3. Kalman filter too slow
4. Lock contention in threads

**Solutions:**

#### Quick Fixes:
```bash
# Option 1: Reduce control frequency
# Edit bilateral_teleop_full_c.c
# Change: #define CONTROL_LOOP_HZ 250
# To:     #define CONTROL_LOOP_HZ 125

# Option 2: Disable CSV logging temporarily
# Comment out CSV write code

# Option 3: Use RAM disk for logs
sudo mkdir /mnt/ramdisk
sudo mount -t tmpfs -o size=512M tmpfs /mnt/ramdisk
# Then write logs to /mnt/ramdisk/
```

#### Profile the Code:
```bash
# Add timing to control loop
# Measure each section:
# - Packet processing: X ms
# - Kalman filter: X ms
# - Control law: X ms
# - Command send: X ms
# - CSV write: X ms

# Find the bottleneck
```

#### Optimization Ideas:
1. **Batch CSV writes** - write every 10 cycles instead of every cycle
2. **Simplify Kalman filter** - use faster implementation
3. **Remove unnecessary computations** in control loop
4. **Increase thread priority** for control thread
5. **Pre-allocate buffers** to avoid malloc() in loop

---

## Expected Performance

### Good Performance Baseline:

```
linuxespnow_receive_enhanced:
  - Should handle 1000+ pkt/s continuously
  - Packet rate should be rock solid
  - If you have 2 ESP32s @ 500Hz each = 1000 pkt/s total

espnow_receiver:
  - Should also handle 1000+ pkt/s
  - Parsing overhead is minimal (<0.1ms per packet)

bilateral_teleop_full_c:
  - With 250 Hz control loop:
    - Each cycle must complete in 4ms
    - Can receive ~500 pkt/s (2 motors @ 250Hz each)
  - With 125 Hz control loop:
    - Each cycle can take up to 8ms
    - Receiving 250 pkt/s (2 motors @ 125Hz each)
```

### If You See:

**Scenario A: All tests show ~1000 pkt/s stable**
→ ✅ Perfect! System is working as intended.

**Scenario B: Test 1 shows 1000 pkt/s, Test 3 shows 500 pkt/s then drops**
→ ⚠️ Control loop overhead. Optimize control loop or reduce frequency.

**Scenario C: Test 1 shows 800 pkt/s initially, drops to 300 pkt/s**
→ ❌ Hardware limitation. Need better WiFi dongle or less interference.

---

## Debug Commands

### Monitor packet rate in real-time:
```bash
# Using enhanced receiver
sudo ./linuxespnow_receive_enhanced wlp1s0 | grep "Total:"

# You should see something like:
# [ 1.0s] Total:    856 pkts | This sec:  856 pkts/s | Avg:  856.0 pkts/s
# [ 2.0s] Total:   1712 pkts | This sec:  856 pkts/s | Avg:  856.0 pkts/s
# [ 3.0s] Total:   2568 pkts | This sec:  856 pkts/s | Avg:  856.0 pkts/s
```

### Check WiFi statistics:
```bash
# Check for errors
ifconfig wlp1s0

# Look for:
# RX errors, dropped, overruns
# If these numbers are increasing → driver/hardware issue
```

### Check CPU usage:
```bash
# While running bilateral_teleop_full_c
top -p $(pgrep bilateral_teleop_full_c)

# Should see:
# %CPU: 50-80% is normal
# %CPU: 100% sustained → may cause drops
```

### Check ESP32 transmission:
```bash
# On ESP32 Serial Monitor:
# Should see packet send confirmations
# Check for ESP-NOW send errors
```

---

## Summary

1. **Run diagnostic suite**: `sudo ./test_packet_reception.sh wlp1s0`
2. **Identify which test fails** (1, 2, or 3)
3. **Apply appropriate solution** from above
4. **Read CODE_COMPARISON.md** for detailed explanation of differences

The enhanced `linuxespnow_receive_enhanced` is specifically designed to help you determine if packet loss is due to your bilateral teleoperation code or the underlying system capability.
