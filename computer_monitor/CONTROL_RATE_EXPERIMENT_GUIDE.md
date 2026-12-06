# Control Rate Optimization Experiment Guide

## Objective
Find the optimal control loop frequency that balances:
- **Transparency** (fast response, accurate tracking)
- **Stability** (smooth torques, no oscillations)
- **Packet loss tolerance** (reliable operation)

## The Trade-off

```
Higher Rate (1000 Hz):
  ✅ More transparent (faster response)
  ✅ Better tracking bandwidth
  ❌ More packet loss (ESP-NOW saturates)
  ❌ Less stable (sensitivity to delays)

Lower Rate (100 Hz):
  ✅ Less packet loss (reliable comm)
  ✅ More stable (forgiving to delays)
  ❌ Less transparent (sluggish response)
  ❌ Lower tracking bandwidth
```

## Experiment Protocol

### Step 1: Modify Control Rate in Code

Edit `bilateral_teleop_full_cv1.c`:
```c
#define CONTROL_LOOP_HZ 500  // ← Change this value
```

Test these rates:
- 100 Hz (baseline - very conservative)
- 250 Hz (moderate)
- 500 Hz (current - balanced)
- 750 Hz (aggressive)
- 1000 Hz (maximum - may be unstable)

### Step 2: Recompile for Each Rate

```bash
cd c_implementation/
gcc -o bilateral_teleop_<RATE>hz bilateral_teleop_full_cv1.c -O3 -Wall -lm -lpthread
```

### Step 3: Run Each Test (~60 seconds)

**Important:** Use consistent test conditions!
- Same physical setup
- Same human operator
- Same movement patterns
- Same duration (~60 seconds minimum)

```bash
sudo ./bilateral_teleop_100hz wlp1s0
# Perform standardized movements:
# 1. Slow circular motions (10 sec)
# 2. Fast back-and-forth (10 sec)
# 3. Gentle resistance (10 sec)
# 4. Quick impulses (10 sec)
# 5. Hold position (10 sec)
# 6. Random movements (10 sec)

# Ctrl+C to stop and save log
```

**Save logs with naming convention:**
```
bilateral_log_100hz_20251215_140000.csv
bilateral_log_250hz_20251215_140200.csv
bilateral_log_500hz_20251215_140400.csv
bilateral_log_750hz_20251215_140600.csv
bilateral_log_1000hz_20251215_140800.csv
```

### Step 4: Organize Logs

```bash
mkdir -p logs/control_rate_sweep/
mv bilateral_log_*hz_*.csv logs/control_rate_sweep/
```

### Step 5: Analyze Results

```bash
cd python_implementation/utilities/
python3 analyze_control_rate_tradeoff.py --logdir ../../logs/control_rate_sweep/ --output ../../analysis_results/
```

**Output:**
1. `control_rate_tradeoff_overview.png` - 4-panel comparison
2. `pareto_frontier_transparency_stability.png` - Trade-off visualization
3. `control_rate_analysis_results.csv` - Detailed metrics
4. `control_rate_scores.csv` - Weighted scoring
5. **Terminal output: OPTIMAL CONTROL RATE**

## Key Metrics to Report

### 1. Packet Loss
```
As control rate increases → Packet loss increases
Expected: 
  100 Hz: ~5%
  500 Hz: ~30%
  1000 Hz: ~60-70% (ESP-NOW saturates)
```

### 2. Transparency (Position RMS Error)
```
As control rate increases → Error decreases (better tracking)
Target: <0.1 rad (5.7°)
```

### 3. Stability (Torque Roughness)
```
As control rate increases → Roughness may increase (instability)
Also check for oscillations (spectral peaks)
```

### 4. Latency (RTT)
```
As control rate increases → RTT may increase (congestion)
Target: <10 ms mean RTT
```

## Expected Results

### Hypothesis
**Optimal rate: 400-600 Hz**

Reasoning:
- Below 400 Hz: Too slow for good haptic feedback
- Above 600 Hz: Packet loss >40% causes instability
- Sweet spot: Balance between responsiveness and reliability

### Pareto Analysis
The plot will show:
- **Non-dominated points** (Pareto frontier)
- **Dominated points** (strictly worse)
- **Optimal point** (best compromise given weights)

## Customizing Weights

If you prioritize stability over transparency:
```bash
python3 analyze_control_rate_tradeoff.py \
    --logdir ../../logs/control_rate_sweep/ \
    --weights 0.3,0.5,0.2  # transparency, stability, packet_loss
```

If you prioritize transparency (haptic quality):
```bash
python3 analyze_control_rate_tradeoff.py \
    --logdir ../../logs/control_rate_sweep/ \
    --weights 0.6,0.3,0.1
```

## For Your Report

### Section: Optimal Control Rate Selection

**Experimental Setup:**
> We conducted a systematic sweep of control loop frequencies from 100 Hz to 1000 Hz to identify the optimal operating point balancing transparency, stability, and packet loss tolerance. Each test consisted of 60 seconds of bilateral teleoperation under identical conditions.

**Metrics:**
- **Transparency:** Position RMS tracking error, velocity correlation
- **Stability:** Torque command smoothness, oscillation detection
- **Packet Loss:** Percentage of control cycles using predicted states

**Results:**
> Figure X shows the Pareto frontier of transparency vs stability. At 500 Hz, the system achieves position RMS error of X.XX rad with Y.Y% packet loss and torque roughness of Z.ZZ Nm/sample. Lower rates (100-250 Hz) showed better stability but unacceptable tracking lag (>50 ms). Higher rates (750-1000 Hz) experienced packet loss >60%, causing intermittent oscillations.

**Conclusion:**
> The optimal control rate was determined to be XXX Hz using multi-objective optimization with weights [0.4, 0.4, 0.2] for transparency, stability, and packet loss respectively. This rate provides a balanced compromise suitable for safe human interaction.

## Troubleshooting

**Problem:** High packet loss at all rates
- Check WiFi interference (run on clear channel)
- Verify ESP32s are sending at correct rate
- Check PC WiFi card performance

**Problem:** Oscillations at all rates
- Reduce KP/KD gains in control law
- Check for mechanical resonances
- Verify motor tuning (current control)

**Problem:** Poor transparency at all rates
- Check encoder calibration
- Verify Kalman filter tuning (Q, R)
- Check for friction/stiction in motors
