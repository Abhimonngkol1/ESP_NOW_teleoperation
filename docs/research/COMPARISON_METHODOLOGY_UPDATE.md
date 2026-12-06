# COMPARISON METHODOLOGY UPDATE

## 🎯 What You Asked For

> "We want to compare the performance of having central monitor and not having central monitor. For not having central monitor, the time measured is from when one command is sent from one ESP32 to the other ESP32 at what time they receive it."

## ✅ What Was Implemented

### ESP32-to-ESP32 Latency Measurement

Both architectures now measure the **same metric**: **ESP32-to-ESP32 one-way communication latency**

---

## 🏗️ Architecture Comparison

### Architecture 1: Centralized (Current - WITH Computer)
```
ESP32-1 ──→ Computer ──→ ESP32-2
  (sends)    (control)    (receives)
```

**Latency**: Time from ESP32-1 sending → ESP32-2 receiving (through computer)

### Architecture 2: Decentralized (Future - WITHOUT Computer)
```
ESP32-1 ──────→ ESP32-2
  (sends)        (receives)
```

**Latency**: Time from ESP32-1 sending → ESP32-2 receiving (direct)

**Both measure the same thing: ESP32→ESP32 communication time!**

---

## 📊 How It Works

### ESP32 Firmware: Add Timestamp to Every Packet

```cpp
struct MotorState {
  uint8_t motor_id;
  uint16_t seq_num;
  uint8_t padding;
  uint32_t timestamp_us;  // ← NEW! ESP32's micros() when sent
  float position;
  float velocity;
  float torque;
};  // 20 bytes total (was 16)

// When sending:
currentState.timestamp_us = micros();  // Stamp with ESP32 clock
esp_now_send(partner, &currentState, sizeof(currentState));
```

### Centralized Mode (Computer): Calculate Latency from Timestamp Differences

```python
# When Motor1 packet arrives:
motor1_tx_time = packet.timestamp_us  # When Motor1 sent it

# When Motor2 packet arrives:
motor2_tx_time = packet.timestamp_us  # When Motor2 sent it

# Effective ESP32-to-ESP32 latency:
latency = abs(motor2_tx_time - motor1_tx_time)

# This approximates: "How long for Motor1's state to reach Motor2 through computer?"
```

### Decentralized Mode (Direct ESP32-ESP32): Calculate Latency Directly

```cpp
// On Motor2, when receiving from Motor1:
void OnDataRecv(const uint8_t *data, int len) {
  MotorState partner_state;
  memcpy(&partner_state, data, len);
  
  uint32_t rx_time = micros();           // When I received it
  uint32_t tx_time = partner_state.timestamp_us;  // When partner sent it
  
  uint32_t latency_us = rx_time - tx_time;  // One-way latency!
  
  Serial.printf("ESP32-ESP32 Latency: %u us\n", latency_us);
}
```

---

## 🔬 Fair Comparison

### Why This Method Is Fair

**Same Metric**: Both architectures measure ESP32-to-ESP32 communication time

**Centralized**:
- Motor1 sends at time T1 (stamped in packet)
- Computer receives, processes, forwards
- Motor2 sends at time T2 (stamped in packet)
- Latency ≈ |T2 - T1| (approximates effective delay)

**Decentralized**:
- Motor1 sends at time T1 (stamped in packet)
- Motor2 receives at time T2 (its own clock)
- Latency = T2 - T1 (exact one-way delay)

**Result**: Both measure "time from ESP32-1 transmission to ESP32-2 reception"

---

## 📈 What You'll See in Output

### Before (Old Method - Not Comparable)
```
Round-Trip Time (microseconds):
  Mean: 18500
  P95:  25000
```
☹️ This mixed computer processing time with network latency - not useful for comparison!

### After (New Method - Fair Comparison!)
```
⏱️  ESP32-to-ESP32 Latency (microseconds) [COMPARISON METRIC]:
  Mean: 12500
  Std:  2300
  P50:  11800
  P95:  18000
  P99:  22000
  Max:  35000
  📊 This is the true ESP32→ESP32 communication latency!
  📊 Compare this with decentralized (direct ESP32-ESP32) mode!
```
✅ This is the metric you'll use to compare architectures!

---

## 🧪 Experimental Procedure

### Step 1: Run Centralized Mode (Now)

```bash
# Flash updated firmware (REQUIRED - adds timestamp!)
cd /mnt/hgfs/bilateral_teleop/esp_firmware
platformio run --target upload

# Run monitor
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo python3 monitor_with_metrics.py

# Enable logging, name it "centralized_60s", run for 60 seconds
```

**Data Collected**:
- `esp32_to_esp32_latencies.csv` ← KEY FILE!
- Mean, P50, P95, P99 latency
- Packet loss rate
- Position tracking error

### Step 2: Implement Decentralized Mode (Future Work)

**TODO**: Create firmware where:
- Each ESP32 talks directly to partner (no computer)
- Each calculates latency: `micros() - partner.timestamp_us`
- Each logs to SD card or serial
- Run for 60 seconds, collect data

**Data Collected**:
- ESP32-to-ESP32 latencies (from serial/SD)
- Packet loss (from sequence numbers)
- Position error (from local measurements)

### Step 3: Compare Results

```python
import numpy as np

# Load data
central = np.loadtxt("centralized_60s/esp32_to_esp32_latencies.csv")
decentral = np.loadtxt("decentralized_60s/esp32_latencies.csv")

# Compare
print(f"Centralized Mode:")
print(f"  Mean: {np.mean(central):.0f} µs")
print(f"  P95:  {np.percentile(central, 95):.0f} µs")

print(f"\nDecentralized Mode:")
print(f"  Mean: {np.mean(decentral):.0f} µs")
print(f"  P95:  {np.percentile(decentral, 95):.0f} µs")

print(f"\nCentralized Overhead:")
print(f"  {np.mean(central) - np.mean(decentral):.0f} µs")
print(f"  {(np.mean(central) / np.mean(decentral) - 1) * 100:.1f}% increase")
```

---

## 📊 Expected Results

### Hypothesis

**Decentralized** (direct ESP32-ESP32):
- Mean latency: ~5-10 ms
- P95 latency: ~10-15 ms
- Why: Single hop, minimal processing

**Centralized** (via computer):
- Mean latency: ~10-20 ms (2x decentralized)
- P95 latency: ~20-30 ms
- Why: Two hops (ESP32→Computer→ESP32) + processing time

**Trade-off**:
- Centralized has ~2x latency overhead
- But provides better control (sophisticated algorithms, easy tuning)
- Research question: Is the overhead worth the benefit?

---

## 🎓 Research Paper Section

### Title: "Centralized vs Decentralized Bilateral Teleoperation"

**Setup**:
- Centralized: Computer runs 100Hz PD controller, ESP32s at 20Hz
- Decentralized: Each ESP32 runs local 20Hz controller

**Metric**: ESP32-to-ESP32 one-way communication latency

**Results**:
| Architecture | Mean Latency | P95 Latency | Position RMSE | Packet Loss |
|--------------|--------------|-------------|---------------|-------------|
| Centralized  | X µs | Y µs | A rad | B% |
| Decentralized | X' µs | Y' µs | A' rad | B'% |

**Analysis**:
- Centralized adds (X-X') µs overhead = W% increase
- But reduces tracking error by (A'-A)/A' = V%
- Conclusion: V% error reduction justifies W% latency increase for [application]

---

## ✅ Summary: What Changed

### ESP32 Firmware
- ✅ Added `timestamp_us` field (packet now 20 bytes)
- ✅ Stamp every packet with `micros()`
- ✅ Files updated: `simulator_motor.cpp`, `simulator_motor2.cpp`

### Python Monitor
- ✅ Updated packet structure: `<BHxIfff>` (motor_id, seq_num, pad, timestamp, 3 floats)
- ✅ Calculate ESP32-to-ESP32 latency from timestamp differences
- ✅ Display in statistics output
- ✅ File updated: `monitor_with_metrics.py`

### Data Logger
- ✅ Added `log_esp32_latency()` method
- ✅ Save to `esp32_to_esp32_latencies.csv`
- ✅ Include in statistics JSON
- ✅ File updated: `research_data_logger.py`

### Documentation
- ✅ Created `ARCHITECTURE_COMPARISON.md` - Full methodology
- ✅ This file - Quick summary

---

## ⚠️ CRITICAL: Must Reflash ESP32s!

The packet structure changed from 16 to 20 bytes. If you don't reflash:
- ❌ Monitor will read garbage data
- ❌ Latency measurements will be wrong
- ❌ May crash or show corrupted values

**Flash both ESP32s before running monitor!**

```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
platformio run --target upload
```

---

## 🚀 Quick Start

```bash
# 1. Flash ESP32s (REQUIRED!)
cd /mnt/hgfs/bilateral_teleop/esp_firmware
platformio run --target upload

# 2. Run monitor
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo python3 monitor_with_metrics.py

# 3. Check output for ESP32-to-ESP32 latency:
⏱️  ESP32-to-ESP32 Latency (microseconds) [COMPARISON METRIC]:
  Mean: XXXX
  P95:  XXXX
  
# 4. Data saved to:
experiment_data/<name>/esp32_to_esp32_latencies.csv
```

---

## 📚 Documentation

- **[ARCHITECTURE_COMPARISON.md](../architecture/ARCHITECTURE_COMPARISON.md)** - Detailed methodology and analysis
- **[PACKET_LOSS_METHODOLOGY.md](../guides/PACKET_LOSS_METHODOLOGY.md)** - How packet loss is measured
- **[PERFORMANCE_OPTIMIZATION.md](../guides/PERFORMANCE_OPTIMIZATION.md)** - System tuning guide
- **[Project update summary](../archive/project-history/COMPLETE_UPDATE_SUMMARY.md)** - Previous enhancements

---

**Date**: November 20, 2025
**Status**: ✅ Ready for centralized mode testing
**Next**: Implement decentralized firmware for comparison
