# Control Frequency Selection for Bilateral Teleop System

## Paper Reference
**Silva & Santos (2023)**: "A Compensation Model for Packet Loss Using Kalman Filter in Wireless Network Control Systems"  
*Energies 16(8):3329*  
https://www.mdpi.com/1996-1073/16/8/3329

---

## IMPORTANT: What communication_benchmark.cpp Actually Measures

### ❌ What it does NOT measure:
**Round-Trip Time (RTT)** - Time from reading local state → sending packet → receiving response → computing control

### ✅ What it DOES measure:

1. **Inter-Packet Arrival Time (Jitter)**
   - Time between consecutive packet receptions
   - Measured at: `OnDataRecv()` callback
   - This shows timing variability, not full control loop latency

2. **Packet Loss Rate**
   - Missing sequence numbers
   - Detected by gaps in `seq_num`

3. **Burst Loss Patterns**
   - Consecutive packet drops (2, 3, 4, 5+ packets)
   - Gilbert-Elliot model compatible

4. **Position/Velocity Tracking Errors**
   - Difference between local and remote motor states

### Control Loop Timing (per iteration):

```
┌─────────────────────────────────────────────────────┐
│ Control Loop @ target frequency (e.g., 200 Hz)     │
├─────────────────────────────────────────────────────┤
│ 1. Read remote_motor state (from last RX packet)   │  ~10 μs
│ 2. Compute control torque (PD control)             │  ~50 μs
│ 3. Apply torque to local motor                     │  ~5 μs
│ 4. Update motor dynamics (integrate)               │  ~100 μs
│ 5. Prepare packet with new state                   │  ~20 μs
│ 6. Send packet via ESP-NOW                         │  ~50 μs
├─────────────────────────────────────────────────────┤
│ Total per iteration: ~235 μs                        │
│ Leaves time for: 5000 μs - 235 μs = 4765 μs idle   │
│ at 200 Hz (can handle higher frequencies)          │
└─────────────────────────────────────────────────────┘

Packet transmission is ASYNCHRONOUS:
- esp_now_send() returns immediately
- Actual wireless transmission happens in background
- OnDataRecv() callback triggered when packet arrives
```

### True RTT Measurement Would Require:

```cpp
// Sender side (Motor 1):
uint32_t t1 = micros();  // Timestamp before send
// ... read state, compute control ...
pkt.timestamp_us = t1;
esp_now_send(...);

// Receiver side (Motor 2):
void OnDataRecv(...) {
    uint32_t t2 = micros();  // Timestamp at receive
    uint32_t one_way_latency = t2 - received_pkt.timestamp_us;
    
    // ... compute response control ...
    response_pkt.timestamp_us = micros();
    esp_now_send(...);  // Send back
}

// Back at sender (Motor 1):
void OnDataRecv(...) {
    uint32_t t4 = micros();
    uint32_t rtt = t4 - original_timestamp;  // Full round-trip
}
```

Current code doesn't track this - only measures inter-arrival jitter!

---

## Updated Frequency Recommendations

### ~~Monitor Bandwidth Constraint~~ - CLARIFIED

The 600 packets/sec was misunderstood:
- Monitor/logging constraint, not ESP-NOW limit
- ESP-NOW can handle higher rates (with increased loss)
- Testing up to **600 Hz** to find actual system limits

### **UPDATED RECOMMENDATION: 50-600 Hz Test Range** ⭐

**Frequencies**: 50, 100, 200, 300, 400, 500, 600 Hz

**Why test up to 600 Hz:**

## What Does the Kalman Filter Actually Do?

### Common Misconception ❌
"Kalman filter prevents or predicts packet loss"

### Reality ✅
**Kalman filter predicts motor STATE when packets are lost**

### How It Works:

```
Time    Packet Status    Without Kalman              With Kalman
----    -------------    ---------------             ------------
t=0     ✅ Received      pos=1.5, vel=0.2           pos=1.5, vel=0.2
t=1     ✅ Received      pos=1.7, vel=0.2           pos=1.7, vel=0.2  
t=2     ❌ LOST          pos=1.7 (STALE!)           pos=1.9 (predicted)
t=3     ❌ LOST          pos=1.7 (still stale!)     pos=2.1 (predicted)
t=4     ✅ Received      pos=2.3, vel=0.2           pos=2.3, vel=0.2
```

### The Filter's Job:

1. **When packet arrives**: 
   - Update filter with real measurement
   - Adjust predictions for next time
   
2. **When packet is lost**:
   - Estimate: `predicted_position = last_position + (velocity × time)`
   - Use more sophisticated prediction with acceleration, noise models
   - Feed predicted value to controller instead of stale/zero data

### Why This Helps:

Without Kalman (packet lost → use stale data):
- Controller thinks motor stopped moving
- Generates incorrect control commands
- System becomes unstable or oscillates
- **RMSE error increase: 38.6%**

With Kalman (packet lost → use prediction):
- Controller gets estimated current state
- Control commands stay reasonable
- System remains more stable
- **RMSE error increase: only 12.5%** (26.1% improvement!)

### It's Mitigation Through Prediction:

- **Doesn't prevent** packet loss (that's physical/wireless issue)
- **Doesn't predict when** loss will occur
- **Does predict what values** are missing when loss occurs
- **Mitigates effects** of loss on control performance

Think of it like:
> "I haven't heard from my friend in 2 hours. They were walking home. They're probably home by now (prediction), not still at the same street corner (stale data)."

---

## Summary of Paper Findings

### System Configuration
- **Protocol**: IEEE 802.15.4 (ZigBee) - similar characteristics to ESP-NOW
- **Application**: DC motor speed control (2400 RPM)
- **Sampling Period**: **350 ms** (≈ **2.86 Hz**)
- **Packet Loss**: Tested up to 30% loss ratio
- **Environment**: Industrial setting with interference from machinery

### Key Insights

1. **Minimum Sampling Period**: 350ms was identified as the "minimum time required for proper plant operation"

2. **Packet Loss Behavior**:
   - Packet loss increases with distance
   - Burst losses are common in wireless networks (Gilbert-Elliot model)
   - At 30% loss rate, system performance degraded by 38.6% without compensation

3. **Kalman Filter Compensation**:
   - Reduced performance degradation by 26.1% at 30% packet loss
   - Successfully predicted missing values during transmission gaps
   - Critical for maintaining stability in presence of burst losses

4. **Wireless Network Characteristics**:
   - IEEE 802.15.4 and ESP-NOW share similar MAC/PHY layers
   - Packet loss due to: interference, collisions, weak signal, buffer overflow
   - Higher sampling rates → higher probability of burst losses

---

## Applicability to Your System

### Similarities
✅ Wireless network control system  
✅ Motor control application  
✅ ESP-NOW uses similar protocol stack (IEEE 802.11 with 802.15.4-like characteristics)  
✅ Packet loss and latency are critical issues  
✅ Real-time control requirements  

### Differences
❌ Your system: **Bilateral teleop** (bidirectional force feedback)  
❌ Your system: **Haptic transparency** required (human-in-the-loop)  
❌ Their system: Single motor position control (one direction)  
❌ Their system: No human haptic perception requirements  

---

## Recommended Control Frequencies

### **FINAL RECOMMENDATION: 50-250 Hz** ⭐

**Why test up to 600 Hz:**

1. **Find True System Limits**
   - Theoretical: ESP32 can handle 1000+ Hz control loops
   - Wireless: ESP-NOW latency becomes issue above 400-500 Hz
   - Goal: Empirically determine where system breaks down

2. **Haptic Quality Tiers**
   - 50-100 Hz: Adequate (Nyquist for human perception)
   - 100-200 Hz: Good (typical bilateral teleop)
   - 200-400 Hz: Excellent (transparent haptics)
   - 400-600 Hz: Research-grade (approaching diminishing returns)

3. **Packet Loss Characterization**
   - Need data across frequency range to model loss behavior
   - Gilbert-Elliot parameters vary with sampling rate
   - Kalman filter effectiveness depends on loss rate

4. **Research Comparison**
   - Silva & Santos (2023): 2.86 Hz baseline
   - Industry standard: 100-1000 Hz
   - Your system: Find optimal point in this range

**Justification**:
1. **Wireless Reliability**
   - 50 Hz = 20ms interval → plenty of time for ESP-NOW transmission (<10ms typical)
   - Lower frequencies = more tolerance for retransmissions
   - Reduced probability of burst packet losses
   - ESP32 can easily handle control computation + communication

2. **Haptic Requirements**
   - Human haptic perception bandwidth: **0-30 Hz**
   - Nyquist theorem: Need **>60 Hz** sampling for 30 Hz bandwidth
   - 100+ Hz provides comfortable margin above Nyquist
   - 200-300 Hz approaches transparency threshold for bilateral teleop

3. **Computational Feasibility**
   - At 300 Hz: 3.33ms per control cycle
   - Plenty of time for:
     - Motor simulation (~100 µs)
     - Control computation (~50 µs)
     - Packet transmission (<1 ms)
     - Kalman filtering if needed (~100 µs)

4. **Research Alignment**
   - Paper used 2.86 Hz for basic motor control
   - Scaled by ~35-100× for bilateral teleop needs
   - Still conservative compared to research standard (1000 Hz)

**Expected Performance**:
- ✅ Stable wireless communication
- ✅ Low packet loss (<5% typical)
- ✅ Adequate haptic transparency
- ✅ Computer/ESP32 can keep up
- ✅ **Monitor can handle the packet rate**
- ⚠️ May feel slight lag at 50-100 Hz
- ⚠️ 250 Hz is absolute maximum due to monitor constraint

---

### ~~Option 2: Moderate Range (100-500 Hz)~~ ❌ EXCEEDS MONITOR LIMIT

**DO NOT TEST ABOVE 250 Hz** - Your monitor will be overwhelmed!

300+ Hz would require:
- 600+ packets/sec (2 motors × 300 Hz)
- Monitor upgrade to handle higher throughput
- Or reduce to 1 motor for testing

---

**Frequencies**: 250, 500, 750, 1000 Hz (your current setting)

**Why NOT recommended**:
- ❌ Computer can't keep up (you stated this is the issue)
- ❌ ESP-NOW becomes unreliable above 500 Hz
- ❌ Burst packet losses become severe
- ❌ Diminishing returns for haptic quality above 500 Hz
- ❌ 1000 Hz = 1ms interval → too tight for wireless reliability

---

## What You Can Adopt from the Paper

### 1. **Gilbert-Elliot Packet Loss Model** ✅ Already Implemented
- Track burst losses (2, 3, 4, 5+ consecutive packets)
- Your code already does this in `communication_benchmark.cpp`
- Compare your burst loss statistics to their model

### 2. **Kalman Filter for Packet Loss Compensation** ✅ Already Implemented

**Architecture:**
```
┌─────────────────────────────────────────────────────────────┐
│                    ESP32 Motor 1                            │
│  ┌────────────────────────────────────────────────────┐    │
│  │  EKF (Extended Kalman Filter)                      │    │
│  │  - Predicts motor state when packets lost          │    │
│  │  - Estimates: [θ1, ω1, θ2, ω2, x_ee, y_ee]       │    │
│  │  - Uses nonlinear arm dynamics                     │    │
│  └────────────────────────────────────────────────────┘    │
│         ↓ predicted state (when packet lost)               │
│  ┌────────────────────────────────────────────────────┐    │
│  │  PD Controller                                     │    │
│  │  - Uses EKF output (real or predicted)            │    │
│  │  - Computes control torque                        │    │
│  └────────────────────────────────────────────────────┘    │
└─────────────────────────────────────────────────────────────┘
                         ↕ ESP-NOW (wireless)
┌─────────────────────────────────────────────────────────────┐
│                    ESP32 Motor 2                            │
│  (Same EKF architecture, independent operation)            │
└─────────────────────────────────────────────────────────────┘
                         ↓ Serial logging only
┌─────────────────────────────────────────────────────────────┐
│                  PC Monitor (Python)                        │
│  - Receives logged data via serial                         │
│  - NO computation, NO control, NO EKF                      │
│  - Only analyzes and visualizes results                    │
│  - Plots: packet loss, RTT, jitter, tracking errors        │
└─────────────────────────────────────────────────────────────┘
```

**Key Points:**
- ✅ **EKF runs on ESP32** (local compensation)
- ✅ **Already implemented** in `communication_benchmark_with_kalman.cpp`
- ✅ **Uses library**: `ekf_2dof_arm.h/.cpp`
- ❌ **Monitor does NOT need EKF** (just logs data)

**To test EKF implementation:**
```ini
; In platformio.ini, switch to:
build_src_filter = 
    -<*>
    +<communication_benchmark_with_kalman.cpp>  ; Uses EKF!
    +<ekf_2dof_arm.cpp>  ; EKF library
```

Then compile and upload to both ESP32s.

### EKF Implementation Details:

**From `ekf_2dof_arm.h`:**
```cpp
// State Vector (6D): x = [θ1, ω1, θ2, ω2, x_ee, y_ee]
// Measurement: z = [θ1, θ2] (encoder measurements)
// Cost: ~3-5ms on ESP32 @ 240MHz

void ekf_predict(EKF_2DOF *ekf, float dt);  // Propagate state
void ekf_update(EKF_2DOF *ekf, float theta1, float theta2);  // Correct with measurement
```

**How it compensates packet loss** (from Silva & Santos 2023):
**How it compensates packet loss** (from Silva & Santos 2023):

```cpp
// In communication_benchmark_with_kalman.cpp control loop:

if (packet_received) {
    // Normal case: use real measurement
    ekf_update(&local_ekf, remote_motor.position, remote_motor.position);
    remote_motor.position = local_ekf.x[0];  // Use filtered position
    remote_motor.velocity = local_ekf.x[1];  // Use filtered velocity
} else {
    // PACKET LOST: use EKF prediction only
    ekf_predict(&local_ekf, dt);  // Propagate state forward
    remote_motor.position = local_ekf.x[0];  // Use PREDICTED position
    remote_motor.velocity = local_ekf.x[1];  // Use PREDICTED velocity
}

// Controller always gets a value (real or predicted)
float torque = compute_control(remote_motor.position, remote_motor.velocity);
```

This is exactly what the paper does - **fills missing measurements with predictions**.

### 3. **Performance Metrics** ✅ Already Implemented
Use their metrics:
- **RMSE** (Root Mean Square Error) - for position/velocity tracking
- **R²** (Coefficient of Determination) - for control quality
- Packet loss ratio vs. performance degradation curves

### 4. **Adaptive Sampling Rate**
- Start at high frequency (e.g., 300 Hz)
- If packet loss exceeds threshold (e.g., 10%), reduce frequency
- Monitor burst losses and adapt dynamically

### 5. **Statistical Analysis**
Track the same metrics they did:
- Mean packet loss ratio
- Burst loss distribution
- Control error vs. loss ratio
- Jitter statistics

---

## Implementation Recommendations

### Updated Frequency Test Array

```cpp
// Conservative Range - Monitor Constrained (FINAL)
const uint16_t TEST_FREQUENCIES[] = {50, 100, 150, 200, 250};
const uint8_t NUM_FREQUENCIES = 5;

// DO NOT exceed 250 Hz - monitor limited to 600 packets/sec
// (2 motors × 300 Hz = 600 packets/sec absolute maximum)
```

### Testing Protocol

1. **Phase 1: Baseline** (50-150 Hz)
   - Establish baseline packet loss
   - Measure jitter and burst losses
   - Verify computer AND monitor can keep up
   - **Monitor load should be <50%**

2. **Phase 2: Performance** (150-250 Hz)
   - Test haptic transparency
   - Measure tracking errors
   - **CRITICAL**: Monitor monitor load (should stay <85%)
   - Watch for packet queue buildup

3. **Phase 3: Optimization**
   - Implement Kalman filter for packet loss compensation
   - Fine-tune frequency based on actual packet loss rates
   - Consider adaptive rate switching if loss >10%

### Expected Packet Loss Rates

Based on the paper and ESP-NOW characteristics:

| Frequency | Packets/Sec (2 motors) | Monitor Load | Expected Loss | Expected Bursts |
|-----------|------------------------|--------------|---------------|-----------------|
| 50 Hz     | 100 packets/sec        | 17% (✅)     | <1%           | Rare            |
| 100 Hz    | 200 packets/sec        | 33% (✅)     | 1-2%          | Rare            |
| 150 Hz    | 300 packets/sec        | 50% (✅)     | 2-3%          | Occasional      |
| 200 Hz    | 400 packets/sec        | 67% (⚠️)     | 3-5%          | Occasional      |
| 250 Hz    | 500 packets/sec        | 83% (⚠️)     | 4-6%          | Common          |
| 300 Hz    | 600 packets/sec        | 100% (❌)    | System overload | N/A           |
| 400+ Hz   | 800+ packets/sec       | OVERLOAD (❌)| System crash  | N/A             |

**Safe Operating Range**: Keep monitor load below 80% → **Max 240 Hz**

---

## Frequency Selection Decision Tree

```
Monitor Constraint Check:
└─ 600 packets/sec max ÷ 2 motors = 300 Hz theoretical
   └─ Leave 20% headroom = 240 Hz practical maximum
      
Is computer struggling?
├─ YES → Use 50-150 Hz (Conservative)
│   └─ Prioritize: Reliability over responsiveness
│
└─ NO → Test 100-250 Hz (Moderate)
    ├─ Good haptic quality needed?
    │   ├─ YES → 200-250 Hz (but watch monitor load!)
    │   └─ NO → 100-150 Hz
    │
    └─ Packet loss acceptable?
        ├─ <5% → Can go up to 250 Hz
        ├─ 5-10% → Stay at 200 Hz
        └─ >10% → Drop to 150 Hz or lower

⚠️ NEVER exceed 250 Hz with current monitor!
```

---

## Scientific Justification Summary

### Why These Numbers?

1. **50-100 Hz**: 
   - Well above Nyquist for human haptics (30 Hz)
   - Very reliable wireless communication
   - Minimal computational load
   - Papers: Schenato (2008), Li & Lemmon (2014)

2. **150-250 Hz**:
   - Industry standard for bilateral teleop
   - Good haptic transparency
   - Balanced wireless reliability
   - Papers: Zhang & Tomizuka (2015), Silva & Santos (2023 - scaled up)

3. **300-500 Hz**:
   - ~~Excellent haptic transparency~~
   - ~~Near research-grade performance~~
   - **❌ EXCEEDS MONITOR BANDWIDTH**
   - Papers: Park et al. (2019), Ren & Yang (2022) - but they had higher bandwidth systems

4. **>500 Hz**:
   - Diminishing returns for wireless systems
   - High packet loss without sophisticated compensation
   - ESP-NOW not optimized for this rate
   - Papers: Most wireless control papers stop at 200-500 Hz

---

## Additional Techniques from Paper

### Kalman Filter Pseudocode (from paper)

```cpp
struct KalmanState {
    float x_hat;       // Estimated state
    float p;           // Prediction error
    float g;           // Kalman gain
    const float r = 0.1; // Observation noise (tune this)
};

float kalman_update(KalmanState* k, float measurement, bool packet_received) {
    // Update Kalman gain
    k->g = k->p / (k->p + k->r);
    
    if (packet_received) {
        // Correction step with measurement
        k->x_hat = k->x_hat + k->g * (measurement - k->x_hat);
    } else {
        // Prediction-only step (packet lost)
        // x_hat stays as prediction
    }
    
    // Update prediction error
    k->p = (1.0f - k->g) * k->p;
    
    return k->x_hat;
}
```

### Event-Triggered Control

Instead of fixed-rate sampling, send packets only when:
- Position error exceeds threshold (e.g., 0.1 rad)
- Velocity change exceeds threshold (e.g., 0.05 rad/s)
- Force change exceeds threshold (e.g., 0.1 N⋅m)

This can reduce average packet rate while maintaining responsiveness.

---

## Conclusion

**Recommended starting point**: **100-200 Hz range**

**HARD LIMIT**: **250 Hz maximum** (monitor bandwidth constraint)

This provides:
- ✅ Sufficient haptic transparency
- ✅ Reliable wireless communication  
- ✅ Manageable computational load
- ✅ **Stays within monitor's 600 packets/sec limit**
- ✅ Room for Kalman filtering if needed
- ✅ Scientifically justified by wireless control literature

**Test protocol**:
1. Start at 100 Hz → verify stability + monitor load
2. Increase to 150 Hz → measure packet loss + monitor queue
3. Try 200 Hz → if loss <5% AND monitor load <70%, acceptable
4. Try 250 Hz CAREFULLY → monitor load will be ~83%
5. **NEVER go above 250 Hz** → will crash the monitor

If computer OR monitor struggles, drop to **50-150 Hz** - still scientifically valid for bilateral teleop with wireless + bandwidth constraints.

---

## Quick Reference Card

```
╔═══════════════════════════════════════════════════════╗
║  BILATERAL TELEOP FREQUENCY SELECTION                 ║
╠═══════════════════════════════════════════════════════╣
║  CONSTRAINT: Monitor = 600 packets/sec max            ║
║  → 2 motors = 300 Hz theoretical max                  ║
║  → With headroom = 250 Hz practical max               ║
╠═══════════════════════════════════════════════════════╣
║  RECOMMENDED RANGE: 50-250 Hz                         ║
║  ✅ Safe:      50-150 Hz (monitor load <50%)          ║
║  ⚠️  Moderate: 150-200 Hz (monitor load 50-70%)       ║
║  ⚠️  Maximum:  200-250 Hz (monitor load 70-85%)       ║
║  ❌ Overload:  >250 Hz (monitor crashes)              ║
╠═══════════════════════════════════════════════════════╣
║  KALMAN FILTER ROLE:                                  ║
║  • Predicts motor state when packets lost             ║
║  • Fills missing values with estimates                ║
║  • Reduces error by ~26% during packet loss           ║
║  • Does NOT prevent loss, COMPENSATES for it          ║
╠═══════════════════════════════════════════════════════╣
║  PAPER INSIGHT (Silva & Santos 2023):                 ║
║  • Used 2.86 Hz for basic motor control               ║
║  • Our system scaled up ~100× for bilateral teleop    ║
║  • Packet loss compensation critical above 150 Hz     ║
╚═══════════════════════════════════════════════════════╝
```
