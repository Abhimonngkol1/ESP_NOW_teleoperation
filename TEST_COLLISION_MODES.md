# test_collision.c - Operating Modes Guide

## Overview
`test_collision.c` is a simplified diagnostic tool for testing packet reception, parsing, and transmission in the bilateral teleop system. All Kalman filtering and disturbance observer code has been removed to focus on core packet handling.

## Three Operating Modes

### Mode 0: RX + UNPACK ONLY
**Purpose:** Test packet reception and parsing without any transmission.

**What it does:**
- Receives ESP-NOW packets from both motors
- Parses packets and extracts MotorState data
- Routes packets to motor1 or motor2 based on MAC whitelist
- Tracks packet loss and sequence numbers
- NO transmission - RX only

**Run command:**
```bash
sudo ./test_collision wlp2s0 rx
```

**Expected output:**
- Packet count for each motor increasing
- Position/velocity data updating
- Packet loss statistics (should be near 0%)
- No TX activity

---

### Mode 1: RX + UNPACK + TX (Echo Mode)
**Purpose:** Test full RX→parse→TX pipeline at 500Hz by echoing received data back.

**What it does:**
- Receives and parses packets (like Mode 0)
- Control loop runs at 500Hz
- Echoes back the position/velocity received from each motor
- Sends torque = 0 (no control force)
- Maintains 500Hz TX rate regardless of RX rate

**Run command:**
```bash
sudo ./test_collision wlp2s0 rxtx
```

**Expected output:**
```
[Echo] Iter:500 M1(pos:1.234 vel:0.567) M2(pos:2.345 vel:0.678) Sent:1000
[Echo] Iter:1000 M1(pos:1.235 vel:0.568) M2(pos:2.346 vel:0.679) Sent:2000
```
- Echo status printed every second (500 iterations)
- Position/velocity values should match what motors are sending
- Sent count increases by 1000 per second (2 motors × 500Hz)

**What to verify:**
1. RX packets are being received and parsed correctly
2. TX commands are being sent at 500Hz (1000 total/sec for 2 motors)
3. Position/velocity in echo matches what motors are transmitting
4. Motors should see commands but with zero torque (no motion)

---

### Mode 2: RX + UNPACK + PID + TX (Full Control)
**Purpose:** Full bilateral teleoperation with PID control.

**What it does:**
- Receives and parses packets
- Applies bilateral impedance control algorithm
- Computes torque commands based on position/velocity errors
- Sends torque commands at 500Hz
- Motors actively follow each other

**Run command:**
```bash
sudo ./test_collision wlp2s0 pid
# OR just:
sudo ./test_collision wlp2s0
# (pid is default)
```

**Expected output:**
```
[Control] Iter:500 M1_fresh:1(stale:0) M2_fresh:1(stale:0) M1_pkts:2500 M2_pkts:2500
[Stats] RTT: m1=2.3ms m2=2.4ms | Bilateral: m1=5.1ms m2=5.3ms | Loss: m1=0.0% m2=0.0%
```

**What to verify:**
1. Motors actively follow each other
2. Low latency (RTT < 5ms typical)
3. Low packet loss (< 1%)
4. Smooth bilateral force feedback

---

## Key Differences Between Modes

| Feature | Mode 0 (rx) | Mode 1 (rxtx) | Mode 2 (pid) |
|---------|-------------|---------------|--------------|
| RX packets | ✓ | ✓ | ✓ |
| Parse packets | ✓ | ✓ | ✓ |
| Control thread | ✗ | ✓ (500Hz) | ✓ (500Hz) |
| TX packets | ✗ | ✓ (echo) | ✓ (control) |
| Torque commands | ✗ | 0.0 (passive) | Calculated |
| Motors move | ✗ | ✗ | ✓ |

---

## Troubleshooting

### Mode 0: No packets received
- Check interface name: `ip link show`
- Verify ESP32s are transmitting: check their serial output
- Check MAC whitelist matches your ESP32 MACs

### Mode 1: Echo not working
- Verify Mode 0 works first (RX must work before TX)
- Check echo output: position/velocity should be non-zero if motors are moving
- Verify commands_sent increases by ~1000/sec

### Mode 2: Motors not moving
- Verify Mode 1 works first (TX pipeline must work)
- Check control gains (Kp, Kd in code)
- Verify motors are receiving non-zero torque commands
- Check ESP32 serial output for command reception

---

## Code Simplifications

### What was removed:
- All Kalman filter code (structs, init, predict, update)
- All disturbance observer code (structs, init, estimate)
- Filtered position/velocity fields
- Innovation and disturbance statistics
- Complex state estimation logic

### What remains:
- Raw position/velocity from ESP32 packets
- Simple linear impedance control: `torque = Kp*pos_err + Kd*vel_err - damping*vel`
- Packet loss tracking (using high-byte of sequence number)
- RTT and bilateral delay metrics
- 500Hz control loop with real-time scheduling

---

## Performance Targets

### Typical Performance (good setup):
- **Packet Loss:** < 0.5% per motor
- **RTT:** 2-4 ms per motor
- **Bilateral Delay:** 4-8 ms
- **Control Loop:** Stable at 500Hz (2ms period)

### Degraded Performance (needs investigation):
- **Packet Loss:** > 2%
- **RTT:** > 10 ms
- **Bilateral Delay:** > 15 ms
- **Control Loop:** Jitter or missed cycles

---

## Next Steps

1. **Test Mode 0:** Verify RX and parsing work correctly
2. **Test Mode 1:** Verify echo at 500Hz (TX pipeline works)
3. **Test Mode 2:** Verify full control (motors follow each other)
4. **Optimize:** If packet loss or latency is high, investigate:
   - WiFi channel congestion
   - ESP32 TX queue overflow
   - Linux scheduler priority
   - Network buffer sizes

---

## Additional Notes

- The code now uses **raw state** directly from ESP32 packets
- No filtering means packet loss is immediately visible in motor behavior
- Echo mode is useful for diagnosing TX issues without moving motors
- The hexdump debug output is disabled but can be re-enabled if needed
- Sequence number tracking uses the **high byte** of seq_num (ESP32 increments byte 3)

