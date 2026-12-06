# Packet Reception Debugging Guide

## Problem
`bilateral_teleop_full_c` sometimes fails to receive packets, even though `espnow_receiver` works reliably.

## What We Fixed
✅ **Socket binding now uses `PACKET_OTHERHOST` (line 643)** - This is CRITICAL for monitor mode!

Both programs now have identical socket binding code:
```c
sll.sll_pkttype = PACKET_OTHERHOST;  // CRITICAL: Must use OTHERHOST for monitor mode!
```

## Key Differences Between the Programs

### espnow_receiver.c
- **Single-threaded** - Simple main loop
- **No MAC filtering** - Accepts packets from ALL ESP32 devices
- **No control loop** - Only receives and displays packets
- **No transmission** - Receive-only program

### bilateral_teleop_full_c.c
- **Multi-threaded** - RX thread, TX thread, Control thread
- **Strict MAC filtering** - Only accepts packets from whitelisted MACs
- **Full control loop** - Kalman filter, disturbance observer, impedance control
- **Bidirectional** - Receives AND transmits ESP-NOW packets

## Potential Issues & Solutions

### 1. MAC Address Filtering
**Problem:** If your ESP32 MAC addresses don't match the whitelist, packets will be silently dropped!

**Check:** Lines 88-93 in `bilateral_teleop_full_c.c`
```c
static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};  // Motor 1 ✅
static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};  // Motor 2 ✅
```

**Solution:** Run `espnow_receiver` first to see actual MAC addresses, then update these!

### 2. BPF Filter Differences
Both programs use the SAME BPF filter, so this is NOT the issue.

### 3. Thread Priority Issues
**Problem:** Real-time thread priority might not be set (need sudo privileges)

**Check:** Look for these messages at startup:
```
[Thread] Pinned to CPU 0
[Thread] Set real-time priority 99
```

If you DON'T see these, you're not running with `sudo` or don't have RT permissions.

**Solution:** Always run with `sudo`:
```bash
sudo ./bilateral_teleop_full_c wlp1s0
```

### 4. Buffer/Queue Overflow
**Problem:** If packets arrive faster than the control loop can process, the kernel buffer fills up.

**Symptoms:**
- Works for a few seconds, then stops
- High packet loss rate
- No "recvfrom error" messages

**Solution:** Check queue status in debug output (every 500 packets):
```
Queue: 12/100 used
```

If this approaches 100, your control loop is too slow!

### 5. WiFi Monitor Mode Not Set Correctly
**Problem:** Interface not actually in monitor mode, or on wrong channel.

**Verify:**
```bash
iwconfig wlp1s0
```

Should show:
```
Mode:Monitor
Frequency:2.412 GHz (Channel 1)
```

**Fix:**
```bash
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1
```

### 6. CPU Core Affinity Issues
**Problem:** RX thread not pinned to dedicated core, gets interrupted.

**Check:** System has multiple cores:
```bash
nproc
```

If you only have 1 core, thread affinity won't help!

### 7. Socket Buffer Size
**Problem:** Default kernel socket buffer too small for high packet rates.

The program tries to increase buffer size (lines not shown), but kernel might limit it.

**Check current limit:**
```bash
cat /proc/sys/net/core/rmem_max
```

**Increase if needed:**
```bash
sudo sysctl -w net.core.rmem_max=26214400
sudo sysctl -w net.core.rmem_default=26214400
```

### 8. Packet Collision with TX Thread
**Problem:** When TX thread sends packets, it might briefly block the RX thread.

**Evidence:** Packet loss spikes at 500 Hz (same as TX rate)

**Solution:** Already implemented - RX and TX use separate sockets!

### 9. ESP32 Firmware Issues
**Problem:** ESP32s not actually transmitting at expected rate.

**Verify:** Run `espnow_receiver` and check packet rate:
```
Motor 1: 495 pkt/s ✅
Motor 2: 498 pkt/s ✅
```

If rates are low, problem is in ESP32 firmware, not PC code!

## Step-by-Step Debugging Procedure

### Step 1: Verify WiFi Monitor Mode
```bash
iwconfig wlp1s0
```

Expected: `Mode:Monitor` on `Channel 1`

### Step 2: Test with Simple Receiver First
```bash
sudo ./espnow_receiver wlp1s0
```

Let it run for 30 seconds, then Ctrl+C. Check:
- ✅ Packet rate > 400 pkt/s per motor
- ✅ Packet loss < 5%
- ✅ MAC addresses displayed

**If this fails, problem is NOT in bilateral_teleop_full_c!** Check WiFi setup, ESP32 firmware, or interference.

### Step 3: Note Actual MAC Addresses
From `espnow_receiver` output:
```
MAC: A8:42:E3:CA:2D:E4
```

**CRITICAL:** These MUST match the whitelist in `bilateral_teleop_full_c.c` lines 88-93!

### Step 4: Update MAC Whitelist (if needed)
If MACs don't match, edit `bilateral_teleop_full_c.c`:
```c
static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};  // YOUR MAC HERE
static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};  // YOUR MAC HERE
```

Then recompile:
```bash
gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread
```

### Step 5: Test Full Control System
```bash
sudo ./bilateral_teleop_full_c wlp1s0
```

Watch for these indicators:

#### Success Indicators ✅
```
[RX Thread] Started
[TX Thread] Started  
[Control Thread] Started
[Thread] Pinned to CPU 0
[Thread] Set real-time priority 99

Packet #500: ...
Queue: 5/100 used
Packets RX: 4523 (493 pkt/s)
Routed M1: 2261
Routed M2: 2262
```

#### Failure Indicators ❌
```
Packets RX: 0 (0 pkt/s)          <-- NO PACKETS RECEIVED!
Routed M1: 0                      <-- NOTHING ROUTED!

❌ Warning: No data from Motor 1  <-- MAC MISMATCH!
❌ Warning: No data from Motor 2
```

### Step 6: Check Debug Output
Every 500 packets, you'll see detailed packet info:

```
════════ PACKET #500 DEBUG INFO ════════
Source MAC:     A8:42:E3:CA:2D:E4
Motor ID:       1
Seq Num:        1234
Position:       0.523441 rad
Velocity:       0.000314 rad/s
Torque:         0.000000 Nm
Routing:        Motor 1 (MAC whitelist match) ✅
```

**If you see "DROPPED (not in whitelist)"**, MACs don't match!

### Step 7: Monitor Packet Loss
Wait for status update (every 5 seconds):
```
══════════════════════════════════════════════════════════════════
                    BILATERAL TELEOPERATION STATUS
══════════════════════════════════════════════════════════════════
Packets RX:       4523 (493 pkt/s)
Packets TX:       4500 (491 pkt/s)
Routed M1:        2261 (lost: 12 / 0.53%)    <-- GOOD!
Routed M2:        2262 (lost: 9 / 0.40%)     <-- GOOD!
```

**Good:** Loss < 5%  
**Marginal:** Loss 5-20%  
**Bad:** Loss > 20%

## Comparison Test Script

See `test_packet_reception.sh` in this directory for automated testing.

## If All Else Fails

1. **Run both programs side-by-side:**
   - Terminal 1: `sudo ./espnow_receiver wlp1s0`
   - Terminal 2: `sudo ./bilateral_teleop_full_c wlp1s0`

2. **Compare packet counts** after 30 seconds

3. **If espnow_receiver works but bilateral_teleop_full_c doesn't:**
   - Problem is in bilateral_teleop_full_c code
   - Most likely: MAC filtering (Step 3-4 above)

4. **If neither works:**
   - Problem is WiFi setup, ESP32 firmware, or hardware
   - Check monitor mode, channel, ESP32 serial output

## Known Working Configuration

- **OS:** Linux (tested on Ubuntu 20.04+)
- **WiFi:** Intel AX200 (or similar with monitor mode support)
- **Kernel:** 5.x or newer
- **ESP32:** ESP32-WROOM-32 with modified firmware
- **Channel:** 1 (2.412 GHz)
- **Distance:** < 5 meters (clear line of sight)

## Quick Reference

### Compile
```bash
gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread
gcc -o espnow_receiver espnow_receiver.c -O3 -Wall
```

### Setup WiFi
```bash
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1
```

### Run Tests
```bash
sudo ./espnow_receiver wlp1s0           # Simple test
sudo ./bilateral_teleop_full_c wlp1s0   # Full control system
```

### Check Status
```bash
iwconfig wlp1s0                          # Verify monitor mode
cat /proc/sys/net/core/rmem_max          # Check buffer size
nproc                                    # Check CPU count
```

---
**Last Updated:** 2024-01-XX  
**Status:** ✅ Socket binding fix applied (PACKET_OTHERHOST)
