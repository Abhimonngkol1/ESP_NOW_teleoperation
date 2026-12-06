# Quick Metrics Reference Card

## 🎯 At A Glance: What Each Metric Means

### 1️⃣ Send Delay
```
┌──────┐  WiFi TX  ┌────────┐
│  PC  │ ────────→ │ ESP32  │
└──────┘   200µs   └────────┘
```
**Measures:** How long PC takes to transmit packet  
**Value:** 200-500 microseconds  
**Good:** <500 µs  
**Bad:** >1000 µs (1 ms)

---

### 2️⃣ RTT (Round-Trip Time)
```
┌──────┐           ┌────────┐
│  PC  │ ────────→ │ ESP32  │
│      │ ←──────── │        │
└──────┘   3-5ms   └────────┘
```
**Measures:** PC sends command → ESP32 → PC receives telemetry  
**Value:** 3-5 milliseconds  
**Good:** <5 ms  
**Bad:** >10 ms

**⚠️ NOTE:** This is NOT bilateral response time!

---

### 3️⃣ Motor-to-Motor Response Time ⭐
```
┌────────┐         ┌────────┐
│ Motor1 │ ──────→ │ Motor2 │
│  Move  │ 12-20ms │ Reacts │
└────────┘         └────────┘
```
**Measures:** Motor 1 moves → Motor 2 follows  
**Value:** 12-20 milliseconds  
**Good:** <20 ms  
**Bad:** >30 ms

**✅ THIS is bilateral response time!**

---

### 4️⃣ Control Loop Jitter
```
Send at:  0ms   10ms   20ms   30ms
          ↓     ↓      ↓      ↓
Actual:   0ms   10.1ms 19.9ms 30.2ms
Jitter:        ±0.2ms std dev
```
**Measures:** Consistency of control loop timing  
**Value:** Standard deviation of send intervals  
**Good:** <2 ms  
**Bad:** >5 ms

---

### 5️⃣ Kalman SNR Improvement
```
Raw Signal:     ~~~~~~~~~~~  (noisy)
Filtered:       ———————————  (smooth)
Residual:       .  . .  .    (removed noise)

SNR = Signal Variance / Noise Variance
```
**Measures:** How well Kalman filter reduces noise  
**Value:** dB improvement  
**Good:** >10 dB  
**Bad:** <3 dB

---

## 📊 Complete System Latency Breakdown

```
USER MOVES MOTOR 1 ─────────────────────────────────────────────┐
                                                                 │
┌────────────────────────────────────────────────────────────────┼────┐
│                     MOTOR-TO-MOTOR RESPONSE TIME              │    │
│                         (12-20 ms)                            │    │
│                                                                │    │
│  ┌─────────┐   ┌──────┐   ┌──────┐   ┌──────┐   ┌─────────┐ │    │
│  │ Motor 1 │→→→│ESP32 │→→→│  PC  │→→→│ESP32 │→→→│ Motor 2 │ ↓    │
│  │  Moves  │   │  #1  │   │      │   │  #2  │   │ Reacts  │      │
│  └─────────┘   └──────┘   └──────┘   └──────┘   └─────────┘      │
│       ↑            ↓          ↓          ↓            ↑            │
│       │      Network RTT  Control   Network RTT      │            │
│       │        (2-3ms)   (5-10ms)    (2-3ms)         │            │
│       │            └─────────┘                       │            │
│       │          PC Processing                       │            │
│       │                                              │            │
│       └──────────────────────────────────────────────┘            │
│                  This is what user feels!                         │
└───────────────────────────────────────────────────────────────────┘
```

---

## 🔬 What To Monitor

### Real-Time Display (Every 5 Seconds)
```
⚡ Motor-to-Motor Response Time (Motor 1 → Motor 2):
  Average: 12.34 ms (±2.11 ms)    ← Watch this!
  Range: 8.50 - 18.20 ms

⏱️  Control Loop Jitter:
  Motor1: 1.23 ms std dev          ← Keep low
  Motor2: 1.45 ms std dev

🔬 Kalman Filter Effectiveness:
  MOTOR1:
    Position SNR improvement: 12.3 dB  ← Want >10 dB
    Velocity SNR improvement: 8.7 dB
```

---

## ✅ Performance Targets

| Metric | Excellent | Good | Fair | Poor |
|--------|-----------|------|------|------|
| **Motor Response** | <15 ms | 15-20 ms | 20-30 ms | >30 ms |
| **Control Jitter** | <2 ms | 2-5 ms | 5-10 ms | >10 ms |
| **Kalman SNR** | >10 dB | 5-10 dB | 3-5 dB | <3 dB |
| **Packet Loss** | <0.1% | 0.1-1% | 1-5% | >5% |

---

## 🚨 Troubleshooting Guide

### High Motor Response Time (>30 ms)
```
Symptoms: Motor 2 lags behind Motor 1
Check:
  1. Network RTT (should be <5 ms)
  2. Control loop jitter (should be <5 ms)
  3. Packet loss rate (should be <1%)
Fix:
  - Reduce WiFi interference
  - Optimize control algorithm
  - Boost ESP32 TX power
```

### High Control Jitter (>5 ms)
```
Symptoms: Inconsistent timing, jerky motion
Check:
  1. CPU usage (should be <80%)
  2. Queue status (should be <50% full)
  3. Other processes competing
Fix:
  - Run with sudo for priority
  - Reduce logging frequency
  - Pin to specific CPU core
```

### Low Kalman SNR (<3 dB)
```
Symptoms: Filter not helping much
Check:
  1. Sensor noise level
  2. Process noise tuning
  3. Measurement noise tuning
Fix:
  - Increase measurement noise R
  - Decrease process noise Q
  - Check sensor quality
```

---

## 📝 For Research Papers

### What To Report

**Primary Metric:**
```
Motor-to-motor response time: 12.34 ± 2.11 ms (mean ± std)
```

**Supporting Metrics:**
```
- Control loop jitter: 1.45 ms std dev
- Kalman SNR improvement: 12.3 dB (position), 8.7 dB (velocity)
- Packet loss rate: 0.05%
```

**Comparison:**
```
Centralized architecture: 12.34 ms response time
Decentralized (baseline): ~3 ms direct ESP32↔ESP32
Trade-off: +9 ms latency for advanced control algorithms
```

---

## 💡 Key Insights

### Why RTT ≠ Bilateral Response
```
RTT measures:     PC → ESP32 → PC (network only)
Motor Response:   Motor1 → Motor2 (full system)

Motor Response includes:
  ✓ Network latency (RTT)
  ✓ Control processing time
  ✓ Motor actuation delay
  ✓ Sensor sampling delay
```

### Why Motor Response Matters More
```
For users:       How fast does system feel?      → Motor Response
For comparison:  Which architecture is better?   → Motor Response
For papers:      What's the performance?         → Motor Response

RTT is useful for:
  - Debugging network issues
  - Optimizing WiFi settings
  - Understanding latency components
```

---

## 🎓 Recommended Workflow

### 1. Baseline Measurement
```bash
python3 monitor_with_metrics.py
```
Watch for 1-2 minutes, record:
- Average motor response time
- Control jitter
- Kalman SNR

### 2. Compare Control Modes
```python
CONTROL_MODE = 'linear'     # Test 1
CONTROL_MODE = 'nonlinear'  # Test 2
```
Does adaptive control affect response time?

### 3. Kalman Filter On/Off
```python
USE_KALMAN_FILTER = False   # Test 1
USE_KALMAN_FILTER = True    # Test 2
```
Does filtering improve response time?

### 4. Log & Analyze
```python
START_RESEARCH_LOGGING.sh   # Enable data logging
```
Export to CSV, analyze in Python/MATLAB

---

## 🔧 Quick Fixes

### System feels sluggish?
1. Check motor response time (should be <20ms)
2. If high, check network RTT
3. If RTT good, check control processing time

### Jerky motion?
1. Check control jitter (should be <2ms)
2. Reduce logging frequency
3. Run with higher priority (sudo)

### Noisy signals?
1. Check Kalman SNR (should be >10dB)
2. Tune Q and R matrices
3. Increase measurement noise R if too aggressive

---

**Remember:** Motor-to-motor response time is the metric that matters for bilateral teleoperation!
