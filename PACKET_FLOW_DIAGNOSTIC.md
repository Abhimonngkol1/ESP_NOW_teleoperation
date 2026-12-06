# 🔍 Packet Flow Diagnostic - Finding Where Packets Are Lost

**Date**: December 15, 2025  
**Purpose**: Break down packet loss by stage to identify bottlenecks

## Problem

You're seeing ~30% packet loss from each ESP32. We need to find WHERE packets are being dropped so we can optimize that stage.

## Solution

I've added detailed packet flow tracking to `bilateral_teleop_full_cv1.c` that shows packet loss at each stage:

### 5 Stages of Packet Processing

```
┌──────────────────────────────────────────────────────────────┐
│ STAGE 1: Raw Packets (recvfrom)                             │
│  - Counts every packet received from WiFi                   │
│  - Filters out: too small, our own TX packets               │
├──────────────────────────────────────────────────────────────┤
│ STAGE 2: Parsing (extract fields)                           │
│  - Extract motor_id, seq_num, timestamp, position, etc.     │
│  - Detect struct mismatches and corruption                  │
├──────────────────────────────────────────────────────────────┤
│ STAGE 3: Routing (MAC-based motor assignment)               │
│  - Route to Motor 1 or Motor 2 based on MAC address         │
│  - Drop packets from unknown MACs                           │
├──────────────────────────────────────────────────────────────┤
│ STAGE 4: Control Algorithm (bilateral impedance)            │
│  - Only runs when BOTH motors have fresh data               │
│  - Compute torque commands                                  │
├──────────────────────────────────────────────────────────────┤
│ STAGE 5: Transmission (send commands to ESP32)              │
│  - Send motor commands back via ESP-NOW                     │
│  - Track send failures                                      │
└──────────────────────────────────────────────────────────────┘
```

## New Statistics Tracked

Added to `Statistics` struct:
```c
// Diagnostic counters
uint64_t stage1_raw_packets;        // Raw packets from recvfrom
uint64_t stage2_parsed_ok;          // Successfully parsed
uint64_t stage3_routed_ok;          // Successfully routed
uint64_t stage4_control_processed;  // Processed by control loop
uint64_t stage5_commands_sent;      // Commands transmitted
uint64_t stage_parse_fail;          // Parse errors
uint64_t stage_route_fail;          // Routing failures
uint64_t stage_too_small;           // Packet too small
uint64_t stage_own_packet;          // Our own TX (filtered out)
```

## How to Use

### 1. Run the Program

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_cv1 wlp1s0
```

### 2. Let It Run for 30-60 Seconds

Wait for enough data to collect statistics.

### 3. Stop with Ctrl+C

The program will print a detailed breakdown:

```
╔════════════════════════════════════════════════════════════════════╗
║       PACKET FLOW DIAGNOSTIC - WHERE ARE PACKETS LOST?             ║
╚════════════════════════════════════════════════════════════════════╝

Runtime: 30.0 seconds

STAGE 1: Raw Packets Received (from recvfrom)
  ├─ Total:                15000 packets (500.0 pkt/s)
  ├─ Filtered out (too small):  50 (0.3%)
  ├─ Filtered out (own TX):     200 (1.3%)
  └─ Eligible for parsing:      14750

STAGE 2: Parsing (extract fields from raw bytes)
  ├─ Successfully parsed:  14700 (490.0 pkt/s)
  ├─ Parse errors:         50 (0.3%)
  └─ Loss at Stage 2:      0.3%

STAGE 3: Routing (MAC-based motor assignment)
  ├─ Successfully routed:  14700 (490.0 pkt/s)
  │  ├─ Motor 1:           7350
  │  └─ Motor 2:           7350
  ├─ Route failures:       0 (0.0% - unknown MAC)
  └─ Loss at Stage 3:      0.0%

STAGE 4: Control Algorithm (bilateral impedance control)
  ├─ Processed:            15000 iterations (500.0 Hz)
  └─ Loss at Stage 4:      0.0% (waiting for both motors)

STAGE 5: Transmission (send commands to ESP32)
  ├─ Commands sent:        30000 (1000.0 cmd/s)
  ├─ Commands failed:      0 (0.0%)
  └─ Loss at Stage 5:      0.0%

════════════════════════════════════════════════════════════════════

ESP32 PACKET LOSS (from sequence numbers):
  Motor 1: 5000 received, 2000 lost (28.6% loss)
  Motor 2: 5200 received, 2100 lost (28.8% loss)

════════════════════════════════════════════════════════════════════

DIAGNOSIS:
  ⚠️  HIGH PACKET LOSS (>25%) detected from ESP32!
  Possible causes:
    - WiFi interference (other devices on channel 1)
    - Distance/obstacles between ESP32 and PC
    - ESP32 TX power too low
    - PC WiFi dongle sensitivity issues
```

## Interpreting Results

### Scenario A: Loss at Stage 1 (Low raw packet count)
- **Problem**: WiFi not receiving packets
- **Causes**: Interference, distance, TX power
- **Fix**: Move ESP32 closer, change WiFi channel, boost TX power

### Scenario B: Loss at Stage 2 (High parse errors)
- **Problem**: Struct mismatch or packet corruption
- **Causes**: Wrong struct definition, WiFi corruption
- **Fix**: Verify struct matches ESP32, check WiFi quality

### Scenario C: Loss at Stage 3 (High routing failures)
- **Problem**: Unknown MAC addresses
- **Causes**: ESP32 MAC not in whitelist, interference
- **Fix**: Update MAC addresses in code, filter out other ESP32s

### Scenario D: Loss at Stage 4 (Low control iterations)
- **Problem**: One motor not sending data
- **Causes**: ESP32 crashed, asymmetric packet loss
- **Fix**: Check ESP32 serial output, restart ESP32

### Scenario E: Loss at Stage 5 (High TX failures)
- **Problem**: Can't send commands
- **Causes**: TX socket issue, WiFi full-duplex problem
- **Fix**: Check TX socket, verify monitor mode supports TX

### Scenario F: ESP32 Reports High Loss (But PC stages look good)
- **Problem**: Packets lost IN TRANSIT (WiFi)
- **Causes**: This is the root cause - WiFi environment issue
- **Fix**: WiFi optimization (channel, power, antenna, distance)

## Expected Results

### Good Performance
- Stage 1: 500-1000 pkt/s
- Stage 2: <1% parse errors
- Stage 3: <1% routing failures
- Stage 4: 500Hz control rate
- Stage 5: <1% TX failures
- **ESP32 Loss: <10%**

### Your Current Situation (30% loss)
This will show WHERE the loss happens:
- If Stage 1 is low → **WiFi reception problem**
- If ESP32 reports high loss but PC stages are good → **In-transit WiFi loss**

## Next Steps Based on Diagnosis

1. **If loss is at WiFi level (Stage 1 or ESP32 sequence gaps)**:
   - Try different WiFi channel
   - Reduce distance between ESP32 and PC
   - Boost ESP32 TX power in firmware
   - Try different WiFi dongle
   - Add external antenna

2. **If loss is at parsing (Stage 2)**:
   - Verify struct definition matches ESP32
   - Check for packet corruption (CRC errors)

3. **If loss is at control (Stage 4)**:
   - Increase control loop frequency
   - Optimize Kalman filter
   - Reduce computation time

4. **If loss is at TX (Stage 5)**:
   - Check TX socket configuration
   - Verify monitor mode supports simultaneous RX/TX

## Files Modified

- `/mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/bilateral_teleop_full_cv1.c`
  - Added diagnostic counters to `Statistics` struct
  - Track packets at each stage in RX thread
  - Track control processing in control thread
  - Print detailed breakdown on exit

## Command

```bash
# Setup WiFi
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# Run diagnostic
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_cv1 wlp1s0

# Wait 30-60 seconds, then Ctrl+C
# Read the PACKET FLOW DIAGNOSTIC output
```

## Benefits

1. **Pinpoint bottleneck**: Know exactly where packets are lost
2. **Targeted optimization**: Fix the actual problem, not random guessing
3. **Measure improvements**: See if changes help specific stages
4. **Debug asymmetry**: See if Motor 1 vs Motor 2 have different issues
5. **Validate fixes**: Confirm optimizations actually work

---

**Status**: ✅ Compiled and ready to run  
**Next**: Run the program and analyze the diagnostic output!
