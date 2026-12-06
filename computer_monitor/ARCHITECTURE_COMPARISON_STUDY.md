# Architecture Comparison Study - Experimental Protocol

## Research Question
**Which ESP-NOW bilateral teleoperation architecture provides the best balance of latency, reliability, and tracking performance?**

## Three Architectures Under Test

### Architecture 1: Direct ESP32-to-ESP32 (Baseline)
```
ESP32_A <----ESP-NOW----> ESP32_B
   ↓                         ↓
Motor 1                   Motor 2
```
- **Control:** Distributed (each ESP32 runs control loop)
- **Latency:** Minimal (direct wireless hop)
- **Processing:** Limited (ESP32 constraints)
- **Advantages:** Simplest, lowest latency
- **Disadvantages:** Limited compute, no advanced algorithms

### Architecture 2: Gateway with USB Offload
```
ESP32_A --ESP-NOW--> Gateway_ESP32 --USB--> PC_Monitor --USB--> Gateway_ESP32 --ESP-NOW--> ESP32_B
   ↓                                           ↑                                               ↓
Motor 1                                  (Kalman, Control)                                 Motor 2
```
- **Control:** Centralized (PC computes torques)
- **Latency:** Higher (4 hops: wireless + 2×USB + wireless)
- **Processing:** Advanced (Kalman filter, complex control)
- **Advantages:** Unlimited compute, advanced algorithms
- **Disadvantages:** USB latency, gateway overhead

### Architecture 3: Raw WiFi Packet Filtering (Current)
```
ESP32_A <--ESP-NOW--> PC_WiFi_Dongle (monitor mode) <--ESP-NOW--> ESP32_B
   ↓                         ↑ (Raw packets)                          ↓
Motor 1              (BPF filter, Kalman, Control)                  Motor 2
```
- **Control:** Centralized (PC intercepts all packets)
- **Latency:** Medium (direct wireless, no USB overhead)
- **Processing:** Advanced (full PC capabilities)
- **Advantages:** High throughput, low latency, advanced algorithms
- **Disadvantages:** Requires WiFi dongle in monitor mode

## Benchmarking Metrics

### 1. Communication Performance

#### A. Latency Metrics
- **Round-Trip Time (RTT)**: Time from command sent → state received
  - Mean RTT
  - Median RTT
  - 95th/99th percentile RTT
  - Min/Max RTT
  - **Jitter** (RTT standard deviation)

#### B. Latency Distribution
- Histogram (bins: 0-2ms, 2-5ms, 5-10ms, >10ms)
- CDF (Cumulative Distribution Function)
- Identify outliers (>3σ from mean)

#### C. One-Way Latency (if timestamps synchronized)
- ESP32 → PC latency
- PC → ESP32 latency
- Asymmetry analysis

### 2. Packet Loss Characteristics

#### A. Overall Loss Rate
- Total packets sent
- Total packets received
- Loss rate percentage

#### B. **Packet Loss Clustering** (Critical!)
```
Pattern analysis:
- Isolated losses (1 packet lost)
- Burst losses (2-3 consecutive)
- Severe bursts (4+ consecutive)

Why this matters:
- Isolated losses: Kalman can handle easily
- Bursts: Prediction accumulates error
- Severe bursts: May cause instability
```

#### C. Loss Distribution
- Histogram of consecutive loss lengths
- Temporal distribution (loss over time)
- Correlation with high load periods

### 3. Tracking Performance

#### A. Position Tracking
- RMS error (rad)
- Mean absolute error
- Max error
- Tracking bandwidth (Hz)

#### B. Velocity Tracking
- RMS error (rad/s)
- Correlation coefficient
- Velocity estimation quality

#### C. Bilateral Synchronization
- Position coupling strength
- Phase lag between motors
- Synchronization error

### 4. Control Stability

#### A. Torque Command Quality
- Command smoothness (derivative variance)
- Saturation events (% of time at limits)
- Oscillation detection (FFT analysis)

#### B. System Stability
- Position error variance over time
- Stability margins
- Oscillation frequencies

### 5. Computational Load

#### A. Processing Times
- Kalman filter execution time
- Control computation time
- Packet processing time

#### B. CPU Usage
- Mean CPU utilization
- Peak CPU utilization
- Thread scheduling delays

### 6. Maximum Throughput

#### A. Control Rate Limits
- Maximum stable control rate for each architecture
- Breakdown point (where performance degrades)

## Standardized Test Protocol

### Test Conditions
**Duration:** 120 seconds per test (minimum)
**Repetitions:** 5 trials per architecture per control rate
**Control Rates Tested:** 100, 250, 500, 750, 1000 Hz
**Movement Pattern:** Standardized trajectory

### Standardized Movement Sequence (120 sec)
```
0-20s:   Slow sinusoidal motion (0.2 Hz, amplitude: 1 rad)
20-40s:  Fast sinusoidal motion (1.0 Hz, amplitude: 1 rad)  
40-60s:  Step responses (quick position changes)
60-80s:  Operator applies external forces (resistance)
80-100s: Rapid back-and-forth motions
100-120s: Free movement (operator choice)
```

### Data Collection

#### Log File Naming Convention
```
<architecture>_<rate>hz_trial<N>_<timestamp>.csv

Examples:
arch1_direct_500hz_trial1_20251215_143000.csv
arch2_gateway_500hz_trial1_20251215_143500.csv
arch3_rawwifi_500hz_trial1_20251215_144000.csv
```

#### Required CSV Columns
```
time,iteration,
m1_pos,m1_vel,m1_torque,m1_seq_num,m1_timestamp_us,
m2_pos,m2_vel,m2_torque,m2_seq_num,m2_timestamp_us,
pos_err,vel_err,
torque1_cmd,torque2_cmd,
rtt_m1_ms,rtt_m2_ms,
packets_stale_m1,packets_stale_m2,
packets_lost_m1,packets_lost_m2,
kalman_innovation_m1,kalman_innovation_m2,
cpu_usage_percent
```

## Expected Results

### Hypothesis 1: Latency
```
Expected ranking (lowest to highest):
1. Direct ESP32-ESP32: ~1-3 ms RTT
2. Raw WiFi filtering: ~2-5 ms RTT
3. Gateway USB: ~5-15 ms RTT
```

### Hypothesis 2: Packet Loss
```
At 500 Hz control rate:
1. Direct ESP32-ESP32: ~10-20% (ESP32 radio limited)
2. Raw WiFi filtering: ~20-35% (commodity WiFi better throughput)
3. Gateway USB: ~15-25% (USB latency causes buffering)
```

### Hypothesis 3: Loss Clustering
```
Critical metric for stability!

Expected:
- Direct: More uniform losses (ESP32 radio consistent)
- Gateway: Larger bursts (USB buffering causes clusters)
- Raw WiFi: Moderate bursts (depends on WiFi card quality)
```

### Hypothesis 4: Tracking Performance
```
At 500 Hz (all with Kalman filtering):
- Raw WiFi: Best (low latency + advanced algorithms)
- Gateway: Good (advanced algorithms, higher latency)
- Direct: Moderate (no Kalman, lowest latency)

At 1000 Hz:
- Direct: May break down (ESP32 compute limit)
- Gateway: May have severe losses (USB bottleneck)
- Raw WiFi: Likely optimal (best throughput)
```

## Analysis Workflow

### Step 1: Run Experiments
```bash
# Architecture 1: Direct (program ESP32s with peer-to-peer firmware)
# Run 5 trials at each rate: 100, 250, 500, 750, 1000 Hz

# Architecture 2: Gateway (program gateway ESP32 + PC monitor)
# Run 5 trials at each rate

# Architecture 3: Raw WiFi (current implementation)
./bilateral_teleop_full_cv1 wlp1s0
# Run 5 trials at each rate
```

### Step 2: Organize Data
```bash
mkdir -p logs/architecture_comparison/arch1_direct/
mkdir -p logs/architecture_comparison/arch2_gateway/
mkdir -p logs/architecture_comparison/arch3_rawwifi/

# Move logs to respective directories
```

### Step 3: Run Analysis
```bash
python3 compare_architectures.py \
    --arch1-dir logs/architecture_comparison/arch1_direct/ \
    --arch2-dir logs/architecture_comparison/arch2_gateway/ \
    --arch3-dir logs/architecture_comparison/arch3_rawwifi/ \
    --output results/architecture_comparison/
```

### Step 4: Generate Paper Figures
The analysis script will produce:
1. **Figure 1:** Latency comparison (box plots + CDFs)
2. **Figure 2:** Packet loss clustering (histograms)
3. **Figure 3:** Tracking performance (RMS error vs control rate)
4. **Figure 4:** Stability analysis (torque smoothness, oscillations)
5. **Figure 5:** Architecture trade-off radar chart
6. **Table 1:** Comprehensive metric comparison

## For Your Paper

### Title Suggestion
"Comparative Analysis of ESP-NOW Bilateral Teleoperation Architectures: Direct Peer-to-Peer vs. Centralized Processing with Kalman Filtering"

### Abstract Structure
> We compare three ESP-NOW-based bilateral teleoperation architectures... Direct ESP32-ESP32 achieves lowest latency (X ms) but limited by microcontroller compute constraints. Gateway architecture enables advanced algorithms but suffers from USB overhead (Y ms latency, Z% clustered losses). Raw WiFi packet filtering achieves optimal balance with X ms latency, Y% packet loss, and deadline-based Kalman filtering enabling stable control at Z Hz despite wireless unreliability.

### Key Results to Highlight
1. **Latency-throughput trade-off**: Show which architecture sustains highest control rate
2. **Loss clustering impact**: Demonstrate how burst losses affect stability differently than isolated losses
3. **Kalman filtering effectiveness**: Quantify performance gain from advanced algorithms (Arch 2&3 vs Arch 1)
4. **Optimal architecture identification**: Based on multi-metric analysis

### Contribution Statement
> This work provides the first systematic comparison of ESP-NOW bilateral teleoperation architectures, demonstrating that raw WiFi packet filtering with deadline-based Kalman filtering achieves superior performance over both direct peer-to-peer and gateway-based approaches for control rates up to XXX Hz.
