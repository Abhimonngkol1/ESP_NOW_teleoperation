# Control Loop Frequency & Motor Command Reception Fix

**Date:** December 2, 2025  
**Issue:** Motors not receiving commands + 74% packet loss + severe imbalance

---

## 🔍 Root Causes Identified

### 1. **Network Overload**
- **ESP32s**: Transmitting at 20Hz (50ms interval) = 40 packets/sec from 2 motors
- **Computer**: Sending at 100Hz = 200 packets/sec to 2 motors
- **Total load**: 240 packets/sec causing **74% packet loss**

### 2. **Motor Command Reception Failure**
- Computer was sending broadcast commands **WITHOUT motor_id field**
- Both ESP32s received ALL commands but couldn't differentiate
- Result: Only 368 commands received over entire session (should be ~10,000+)

### 3. **Severe Reception Imbalance**
- Motor1: 98.7% of packets (36,957 received)
- Motor2: 1.3% of packets (487 received)
- **97.4% imbalance** due to packet collision and missing TDMA

---

## ✅ Fixes Applied

### Fix 1: Reduced Control Loop Frequency
**File:** `computer_monitor/monitor_with_metrics.py`

**Change:**
```python
# BEFORE:
time.sleep(0.01)  # 100Hz control loop

# AFTER:
time.sleep(0.02)  # 50Hz control loop
```

**Why 50Hz?**
- Matches ESP32 transmission rate (20Hz motors → 40 RX/sec)
- Reduces computer TX from 200 → 100 packets/sec
- **New total load: 140 packets/sec** (within WiFi capacity)
- This frequency successfully worked in original ESP32↔ESP32 testing

**Network Load Comparison:**
| Component | Before | After |
|-----------|--------|-------|
| ESP32 RX (2 motors @ 20Hz) | 40 pkt/s | 40 pkt/s |
| Computer TX (2 motors) | 200 pkt/s | 100 pkt/s |
| **Total Network Load** | **240 pkt/s** | **140 pkt/s** |
| **Packet Loss** | 74% | Expected <10% |

---

### Fix 2: Added motor_id to Command Packets
**Files Modified:**
- `computer_monitor/monitor_with_metrics.py`
- `esp_firmware/src/simulator_motor.cpp`
- `esp_firmware/src/simulator_motor2.cpp`

#### Computer Side Changes:
```python
# BEFORE - No motor_id, ESP32s couldn't filter:
STRUCT_FORMAT_TX = '<ffff'  # 4 floats = 16 bytes
msg1 = STRUCT_PACK(position, velocity, torque, timestamp)

# AFTER - Includes motor_id for filtering:
STRUCT_FORMAT_TX = '<Bxfffff'  # motor_id + PAD + 5 floats = 24 bytes
msg1 = STRUCT_PACK(1, position, velocity, torque, timestamp, 0.0)  # Motor 1
msg2 = STRUCT_PACK(2, position, velocity, torque, timestamp, 0.0)  # Motor 2
```

#### ESP32 Side Changes:
```cpp
// BEFORE - No way to filter broadcast commands:
struct ComputerCommand {
    float position;
    float velocity;
    float torque;
} receivedCommand;

void OnDataRecv(...) {
    memcpy(&receivedCommand, incomingData, sizeof(receivedCommand));
    // Processes ALL commands!
}

// AFTER - Filters by motor_id:
struct ComputerCommand {
    uint8_t motor_id;       // Which motor (1, 2, etc.)
    uint8_t padding;
    float position;
    float velocity;
    float torque;
    float timestamp;
    float reserved;
} receivedCommand;

void OnDataRecv(...) {
    ComputerCommand cmd;
    memcpy(&cmd, incomingData, sizeof(cmd));
    
    if (cmd.motor_id == MOTOR_ID) {  // ✅ FILTER HERE
        receivedCommand = cmd;
        metrics.packets_received++;
    } else {
        // Ignore commands for other motors
    }
}
```

---

## 📊 Expected Improvements

| Metric | Before | After (Expected) |
|--------|--------|------------------|
| **Packet Loss** | 74% | <10% |
| **Motor1 Commands RX** | 368 total | ~5,000/sec |
| **Motor2 Commands RX** | 368 total | ~5,000/sec |
| **Reception Balance** | 97.4% imbalance | <5% imbalance |
| **Control Loop Rate** | 100Hz (too fast) | 50Hz (optimal) |
| **Network Load** | 240 pkt/s | 140 pkt/s |

---

## 🚀 Next Steps

### 1. **Flash Updated Firmware**
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -e esp32dev -t upload --upload-port /dev/ttyUSB0  # Motor 1
pio run -e esp32dev -t upload --upload-port /dev/ttyUSB1  # Motor 2
```

### 2. **Test Control Loop**
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo python3 monitor_with_metrics.py
```

### 3. **Monitor ESP32 Serial Output**
- Check for "✅ RX cmd for M1" messages (should appear ~50x/sec)
- Check for "⏭️ Ignoring cmd for M2" messages (confirms filtering works)

### 4. **Verify Metrics**
After running for 60 seconds, check:
- [ ] Packet loss < 10%
- [ ] Both motors receiving ~50 commands/sec
- [ ] Reception balance < 5% imbalance
- [ ] Control loop jitter < 20ms

---

## 🔬 Theory: Why Centralized Still Makes Sense

Even at 50Hz (vs ESP32-ESP32's potential 200-1333Hz), centralized architecture provides:

1. **Advanced Algorithms**
   - Kalman filtering (physics-based prediction)
   - Adaptive impedance control (nonlinear gains)
   - Disturbance observer (force estimation)
   - Contact detection & safety

2. **Synchronized Control**
   - Both motor states available simultaneously
   - No ESP-NOW latency between motors (5-12ms)
   - Consistent control law application

3. **Research & Debugging**
   - Real-time data logging
   - Live metrics visualization
   - Easy parameter tuning

**Trade-off:** Lower frequency (50Hz vs 200Hz) but higher intelligence.

---

## 📝 Technical Notes

### Packet Structure Alignment
Both RX and TX packets are now 24 bytes:
- **RX (ESP32→Computer)**: motor_id(1) + pad(1) + seq(2) + timestamp(4) + pos/vel/torque(12) = 20 bytes + 4 padding
- **TX (Computer→ESP32)**: motor_id(1) + pad(1) + 5 floats(20) + 2 padding = 24 bytes

### Why Not Higher Frequency?
- 100Hz was overwhelming ESP-NOW broadcast capability
- ESP32s only send at 20Hz (hardware/timing constraint)
- WiFi monitor mode has ~2-5ms latency overhead
- 50Hz provides 20ms update cycle (acceptable for teleoperation)

### TDMA Still Needed
Motor2 should transmit 25-30ms offset from Motor1 to reduce collisions.
- Motor1: transmits at t=0, 50ms, 100ms...
- Motor2: transmits at t=25ms, 75ms, 125ms...

This requires ESP32 firmware update to implement TDMA synchronization.

---

## 🎯 Success Criteria

✅ **Primary Goals:**
1. Motors receive commands consistently (>90% success rate)
2. Packet loss reduced to <10%
3. Reception balance improved (<10% imbalance)

✅ **Secondary Goals:**
1. Control loop stable at 50Hz
2. Low jitter (<20ms std dev)
3. RTT remains <100ms P99

---

## References
- Original ESP32-ESP32 project: 200-1333Hz control, 5-12ms ESP-NOW latency
- This project: 50Hz centralized control, advanced algorithms
- ESP-NOW broadcast capacity: ~150-200 packets/sec with <5% loss
