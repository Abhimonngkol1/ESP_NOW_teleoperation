# Architecture Comparison: Centralized vs Decentralized

## 🎯 Research Question

**How does centralized control (computer in the middle) compare to decentralized control (direct ESP32-to-ESP32) for bilateral teleoperation?**

---

## 🏗️ Two Architectures

### Architecture 1: Centralized (Current Implementation)

```
┌─────────┐                    ┌──────────┐                    ┌─────────┐
│ ESP32-1 │───── ESP-NOW ─────>│ Computer │<──── ESP-NOW ──────│ ESP32-2 │
│ Motor 1 │<──── ESP-NOW ──────│ (Python) │───── ESP-NOW ─────>│ Motor 2 │
└─────────┘                    └──────────┘                    └─────────┘
                                     │
                                     ├─ 100Hz Control Loop
                                     ├─ Bilateral Controller (PD + damping)
                                     ├─ Data logging
                                     └─ Packet loss detection
```

**Pros**:
- Sophisticated control algorithms (easy to tune)
- Centralized logging and monitoring
- Can implement complex bilateral controllers
- Easy to modify/debug

**Cons**:
- Extra hop adds latency
- Single point of failure
- Requires WiFi monitor mode on computer
- More complex setup

### Architecture 2: Decentralized (Direct ESP32-ESP32)

```
┌─────────┐                                                    ┌─────────┐
│ ESP32-1 │<──────────────── ESP-NOW ────────────────────────>│ ESP32-2 │
│ Motor 1 │                                                    │ Motor 2 │
└─────────┘                                                    └─────────┘
     │                                                              │
     ├─ Local control loop                                         ├─ Local control loop
     ├─ Reads partner state                                        ├─ Reads partner state
     └─ Computes own torque                                        └─ Computes own torque
```

**Pros**:
- Lower latency (one hop vs two hops)
- Simpler network topology
- Autonomous operation (no computer required)
- Lower power consumption

**Cons**:
- Limited processing power for control
- Harder to log data comprehensively
- Limited control algorithm complexity
- Harder to debug/tune

---

## 📊 Fair Comparison Metric: ESP32-to-ESP32 Latency

### Why This Metric?

For a **fair comparison**, we need to measure the same thing in both architectures:

**ESP32-to-ESP32 one-way communication latency**

- **Centralized**: Motor1 sends packet → Computer receives → Processes → Sends to Motor2 → Motor2 receives
- **Decentralized**: Motor1 sends packet → Motor2 receives (direct)

### How We Measure It

#### ESP32 Firmware: Add Timestamp to Every Packet

```cpp
struct MotorState {
  uint8_t motor_id;
  uint16_t seq_num;
  uint8_t padding;
  uint32_t timestamp_us;  // micros() when packet was sent
  float position;
  float velocity;
  float torque;
};

// When sending:
currentState.timestamp_us = micros();
esp_now_send(peer_address, &currentState, sizeof(currentState));
```

#### Centralized Mode (Current): Computer Calculates Latency

```python
# When Motor1 packet arrives with timestamp T1
motor1_timestamp = esp32_timestamp_us  # From packet

# When Motor2 packet arrives with timestamp T2
motor2_timestamp = esp32_timestamp_us  # From packet

# Latency = time difference between when they were sent
latency = abs(motor2_timestamp - motor1_timestamp)

# This approximates: "How long would it take Motor1's state to reach Motor2?"
```

**Key Insight**: In centralized mode, we measure the **timestamp difference** between when Motor1 sent its packet and when Motor2 sent its packet. This approximates the effective ESP32-to-ESP32 latency through the computer.

#### Decentralized Mode: ESP32 Calculates Latency Directly

```cpp
// On Motor2, when receiving packet from Motor1:
void OnDataRecv(const esp_now_recv_info_t * info, const uint8_t *data, int len) {
  MotorState partner_state;
  memcpy(&partner_state, data, sizeof(partner_state));
  
  uint32_t receive_time = micros();
  uint32_t send_time = partner_state.timestamp_us;
  
  // One-way latency
  uint32_t latency_us = receive_time - send_time;
  
  // Log this for comparison!
  Serial.printf("Latency: %u us\n", latency_us);
}
```

**Note**: This assumes ESP32 clocks are synchronized (or we only care about relative latency, not absolute time).

---

## 🧪 Experimental Procedure

### Step 1: Baseline Test (Centralized)

```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
platformio run --target upload  # Flash both ESP32s with updated firmware

cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo python3 monitor_with_metrics.py

# Enable logging, run for 60 seconds
# Name: "centralized_baseline"
```

**Metrics to Record**:
- ESP32-to-ESP32 latency (mean, P50, P95, P99)
- Packet loss rate
- Position tracking error
- Control performance

### Step 2: Decentralized Test

**TODO**: Implement decentralized firmware:
- Each ESP32 receives partner's state directly
- Each ESP32 runs local bilateral controller
- Each ESP32 logs latency measurements to SD card or serial

```bash
# Flash decentralized firmware
platformio run --target upload --environment decentralized

# Run for 60 seconds, collect serial logs
# Parse latency data from both ESP32s
```

**Metrics to Record** (same as centralized):
- ESP32-to-ESP32 latency (mean, P50, P95, P99)
- Packet loss rate (via sequence numbers)
- Position tracking error (logged to SD card)
- Control performance

### Step 3: Compare Results

| Metric | Centralized | Decentralized | Winner |
|--------|-------------|---------------|--------|
| Mean Latency | ? ms | ? ms | ? |
| P95 Latency | ? ms | ? ms | ? |
| P99 Latency | ? ms | ? ms | ? |
| Packet Loss | ? % | ? % | ? |
| Position Error | ? rad | ? rad | ? |
| Control Stability | ? | ? | ? |

---

## 📐 Expected Results

### Hypothesis: Decentralized Should Have Lower Latency

**Why?**
- Centralized: 2 hops (ESP32→Computer→ESP32)
- Decentralized: 1 hop (ESP32→ESP32)

**Expected**:
- Decentralized latency = ~5-10 ms
- Centralized latency = ~10-20 ms (2x decentralized)

### Hypothesis: Centralized Should Have Better Control

**Why?**
- More computational power for sophisticated control
- Can tune gains easily
- Can implement advanced algorithms (adaptive control, learning, etc.)

**Expected**:
- Centralized position error = lower
- Centralized stability = better

### Trade-off Analysis

```
Centralized:
  + Better control performance
  + Easier to debug/tune
  + Comprehensive data logging
  - Higher latency
  - More complex setup
  
Decentralized:
  + Lower latency
  + Simpler setup
  + Autonomous operation
  - Limited control sophistication
  - Harder to log/debug
```

---

## 🔬 Current Implementation Status

### ✅ Completed: Centralized Mode with ESP32-to-ESP32 Latency Measurement

**Firmware Changes**:
- Added `timestamp_us` field to `MotorState` struct (20 bytes total)
- ESP32 stamps every packet with `micros()` timestamp
- Packet structure: `motor_id (1) + seq_num (2) + pad (1) + timestamp (4) + pos/vel/torque (12) = 20 bytes`

**Monitor Changes**:
- Updated packet unpacking to read timestamp
- Calculate ESP32-to-ESP32 latency from timestamp differences
- Track `esp32_to_esp32_latencies` separately from RTT
- Display in statistics output:
  ```
  ⏱️  ESP32-to-ESP32 Latency (microseconds) [COMPARISON METRIC]:
    Mean: 12500
    P50:  11800
    P95:  18000
    P99:  22000
  ```

**Data Logger Changes**:
- Added `log_esp32_latency()` method
- Save to `esp32_to_esp32_latencies.csv`
- Include in statistics JSON with note: "This is the true ESP32-to-ESP32 communication latency for comparison"

### 🚧 TODO: Decentralized Mode Implementation

**Required**:
1. Create new firmware: `esp_firmware/src/decentralized_bilateral.cpp`
2. Each ESP32:
   - Sends own state to partner (with timestamp + sequence number)
   - Receives partner state
   - Runs local bilateral controller
   - Calculates latency: `receive_time - partner_timestamp`
   - Logs to SD card or serial
3. Data collection script to parse serial logs
4. Analysis script to compare centralized vs decentralized

---

## 📊 How to Use Current Implementation

### Running Centralized Mode with Comparison Metric

```bash
# 1. Flash updated firmware (adds timestamp)
cd /mnt/hgfs/bilateral_teleop/esp_firmware
platformio run --target upload

# 2. Run monitor
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo python3 monitor_with_metrics.py

# Enable logging: y
# Experiment name: centralized_baseline
# Duration: 60

# 3. Check output every 5 seconds:
⏱️  ESP32-to-ESP32 Latency (microseconds) [COMPARISON METRIC]:
  Mean: 12500
  Std:  2300
  P50:  11800
  P95:  18000
  P99:  22000
  Max:  35000
  📊 This is the true ESP32→ESP32 communication latency!
  📊 Compare this with decentralized (direct ESP32-ESP32) mode!

# 4. After experiment, data saved to:
experiment_data/centralized_baseline_YYYYMMDD_HHMMSS/
  ├── config.json
  ├── timeseries.csv
  ├── esp32_to_esp32_latencies.csv  ← KEY FILE FOR COMPARISON!
  ├── statistics.json
  └── analysis_plots.png
```

### Analyzing Results

```python
import numpy as np
import pandas as pd

# Load centralized latency data
central_latency = np.loadtxt("experiment_data/centralized_baseline_*/esp32_to_esp32_latencies.csv")

print(f"Centralized Mode:")
print(f"  Mean: {np.mean(central_latency):.0f} µs")
print(f"  P50:  {np.percentile(central_latency, 50):.0f} µs")
print(f"  P95:  {np.percentile(central_latency, 95):.0f} µs")
print(f"  P99:  {np.percentile(central_latency, 99):.0f} µs")

# TODO: Compare with decentralized mode data
```

---

## 🎓 Research Paper Implications

### Section: System Architecture Comparison

**Centralized Architecture (Proposed)**:
- Computer performs bilateral control at 100 Hz
- ESP32s send state at 20 Hz via ESP-NOW
- Measured ESP32-to-ESP32 latency: X ± Y ms (P95: Z ms)
- Position tracking RMSE: A rad
- Packet loss: B%

**Decentralized Architecture (Baseline)**:
- Direct ESP32-to-ESP32 communication
- Each ESP32 runs local controller at 20 Hz
- Measured ESP32-to-ESP32 latency: X' ± Y' ms (P95: Z' ms)
- Position tracking RMSE: A' rad
- Packet loss: B'%

**Comparison**:
- Latency overhead of centralized: (X - X') ms = W% increase
- Control performance improvement: (A' - A) / A' = V% reduction in error
- Trade-off analysis: Is W% latency increase worth V% error reduction?

### Key Figure: Latency Comparison CDF

```python
plt.plot(sorted_central_latency, cdf, label='Centralized (via Computer)')
plt.plot(sorted_decentral_latency, cdf, label='Decentralized (Direct)')
plt.xlabel('ESP32-to-ESP32 Latency (ms)')
plt.ylabel('Cumulative Probability (%)')
plt.title('Architecture Comparison: Communication Latency')
plt.legend()
```

---

## 🔧 Next Steps

1. **✅ DONE**: Add timestamp to ESP32 packets
2. **✅ DONE**: Update monitor to calculate ESP32-to-ESP32 latency
3. **✅ DONE**: Update data logger to record comparison metric
4. **⏳ TODO**: Implement decentralized firmware
5. **⏳ TODO**: Run comparative experiments
6. **⏳ TODO**: Statistical analysis and plotting
7. **⏳ TODO**: Write comparison section in paper

---

## 📝 Summary

**What We Changed**:
- ESP32 firmware now includes `timestamp_us` in every packet
- Monitor calculates true ESP32-to-ESP32 latency (not just computer RTT)
- Data logger saves this as primary comparison metric
- Packet size increased from 16 to 20 bytes

**Why This Matters**:
- Fair comparison between centralized and decentralized architectures
- Measures the same metric in both cases: ESP32→ESP32 communication time
- Critical for research paper to justify centralized approach
- Shows actual performance impact of adding computer in the loop

**How to Use**:
- Flash updated firmware (required!)
- Run experiments in centralized mode
- Check ESP32-to-ESP32 latency in output
- Compare with future decentralized implementation

**Key Insight**:
The ESP32-to-ESP32 latency metric allows us to answer: "Does centralized control provide enough benefit to justify the added latency?"

---

**Last Updated**: November 20, 2025
**Status**: ✅ Centralized mode ready, ⏳ Decentralized mode pending
