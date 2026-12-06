# Packet Reception Decline Analysis

## Observed Behavior

When running `bilateral_teleop_full_c` with only Motor 1 transmitting:

```
[1] RX: 1,933 packets  (1,933 new)
[2] RX: 3,842 packets  (1,909 new) ✅ Sustained high rate
[3] RX: 4,156 packets  (314 new)   ⚠️  DROP!
[4] RX: 4,182 packets  (26 new)    ❌ Very low
[5-23] RX: ~1-10 packets/sec       ❌ Nearly stopped
```

**Key observation**: TX: 0 throughout - no control commands sent!

## Root Cause

The control thread logic required **both motors** to have fresh data before sending commands:

```c
if (motor1_fresh && motor2_fresh) {
    // Compute and send control...
} else {
    // Do nothing - just unlock mutexes
}
```

### Why This Causes Packet Loss

1. **No TX Activity → WiFi Idle**
   - Without transmitted ESP-NOW commands, WiFi channel becomes one-way
   - ESP32 may interpret silence as "peer unreachable"
   - ESP32's ESP-NOW stack may reduce transmission rate or enter backoff

2. **WiFi Adapter Power Management**
   - Linux WiFi drivers have aggressive power saving
   - After initial burst with no TX, adapter may:
     - Enter low-power RX mode (reduced sensitivity)
     - Scan other channels periodically
     - Reduce polling frequency

3. **ESP32 Adaptive Behavior**
   - ESP-NOW has built-in retry and rate adaptation
   - Without ACKs/responses, ESP32 may:
     - Reduce TX power
     - Slow down transmission rate
     - Enter exponential backoff

4. **Monitor Mode Instability**
   - Without active TX to "keep alive" the interface
   - Monitor mode may drift or reduce effectiveness
   - Kernel may deprioritize the interface

## Solution Implemented

Added **SINGLE-MOTOR MODE** with heartbeat commands:

```c
} else if (motor1_fresh || motor2_fresh) {
    // SINGLE-MOTOR MODE: Keep motors alive with heartbeat commands
    // This prevents ESP32 from entering power-save and keeps WiFi active
    
    if (motor1_fresh) {
        motor1_data.last_commanded_torque = 0.0;
        motor1_data.fresh = 0;
        
        // Send low-stiffness command to motor 1 (keeps it responsive)
        MotorCommand cmd1 = {
            .motor_id = MOTOR_ID_1,
            .control_mode = 1,
            .seq_num = (uint16_t)iteration_count,
            .timestamp_us = (uint32_t)get_time_us(),
            .kp = 0.5,   // Low stiffness
            .kd = 0.1,   // Low damping
            .torque_command = 0.0
        };
        
        send_motor_command(sockfd, dev, MOTOR1_MAC, &cmd1);
        stats.commands_sent++;
    }
}
```

### Benefits

1. **Keeps WiFi Channel Active**: Regular TX prevents adapter power-save
2. **ESP32 Responsiveness**: Receiving commands keeps ESP32 engaged
3. **Monitor Mode Stability**: Active bidirectional traffic maintains interface state
4. **Debugging**: Can now test single motors individually

### Debug Output Added

```c
// Print control loop status every second
if (iteration_count % 250 == 0) {
    printf("[Control] Iter:%d M1_fresh:%d M2_fresh:%d M1_pkts:%lu M2_pkts:%lu\n",
        iteration_count, motor1_fresh, motor2_fresh,
        motor1_data.packet_count, motor2_data.packet_count);
}
```

## Additional Fixes Applied

1. **Compilation Errors Fixed**:
   - Added `#define _POSIX_C_SOURCE 199309L` for `CLOCK_MONOTONIC`
   - Added `#define _GNU_SOURCE` for Linux extensions
   - Added `M_PI` definition for strict C11 compliance

2. **Test Script Fixed** (`test_system.sh`):
   - Now correctly detects compilation failures
   - Properly captures gcc exit code (was being masked by `head` pipe)

3. **Dependencies Installed**:
   - `pandas` via system package manager (`python3-pandas`)
   - Updated `requirements.txt`

## Expected Behavior After Fix

Run again with the updated binary:

```bash
sudo ./bilateral_teleop_full_c wlp1s0
```

**Expected output:**
- ✅ Sustained packet reception rate (~500 Hz for Motor 1)
- ✅ TX commands sent every control loop (250 Hz)
- ✅ [Control] debug output showing M1_fresh=1, M2_fresh=0
- ✅ No packet rate decline over time

## Next Steps

1. **Test with updated binary**
2. **Verify sustained RX rate** with single motor
3. **Test with both motors** to verify bilateral control
4. **Analyze packet loss** - should be <1% now

## Technical Insights

### WiFi Monitor Mode Behavior

Monitor mode is **passive** by default - it only listens. But:
- Modern drivers optimize for bidirectional traffic
- TX activity prevents interface from entering low-power states
- Some drivers switch channels automatically if no TX activity

### ESP-NOW Protocol Behavior

ESP-NOW is built on WiFi action frames:
- Has no formal ACK mechanism (unlike WiFi data frames)
- Peer implementations often add their own reliability layer
- Silence can trigger exponential backoff
- Keeping bidirectional traffic is best practice

### Linux Wireless Power Management

Check current power management:
```bash
iwconfig wlp1s0 | grep Power
```

Disable if needed:
```bash
sudo iwconfig wlp1s0 power off
```

This can significantly improve packet reception stability!
