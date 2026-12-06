# Research Paper Structure & Missing Metrics Guide

## What You've Accomplished So Far ✅

### 1. **Three Complete Architectures**
- Direct ESP32-ESP32 (baseline)
- Gateway with USB offload
- Raw WiFi packet filtering (your main contribution)

### 2. **Advanced Control Implementation**
- Deadline-based Kalman filtering (unique contribution!)
- 500 Hz bilateral control loop
- Handles 30% packet loss gracefully

### 3. **Comprehensive Metrics Framework**
- ✅ Latency (RTT, jitter, distribution)
- ✅ Packet loss (rate, clustering, burst analysis)
- ✅ Tracking performance (position/velocity RMS error)
- ✅ Control stability (torque smoothness, oscillations)
- ✅ Computational performance

### 4. **Analysis Tools**
- compare_architectures.py (5 publication figures + table)
- analyze_control_rate_tradeoff.py (optimal rate selection)
- analyze_bilateral_logs.py (individual experiment analysis)

---

## Critical Metrics Still Missing ⚠️

### 1. **Transparency/Haptic Quality (IMPORTANT!)**

**Why it matters:** 
- Bilateral teleoperation is about HUMAN PERCEPTION
- Technical metrics don't tell if it "feels good"
- This is what reviewers will ask about!

**What to measure:**

#### A. Subjective User Evaluation
```
Have 5-10 users test each architecture and rate (1-5 scale):

1. Force reflection clarity
   "How clearly can you feel what the remote motor is doing?"
   
2. Transparency
   "How natural does the interaction feel?"
   
3. Stability/smoothness
   "Does the system feel stable or jittery?"
   
4. Responsiveness
   "How quickly does the system respond to your inputs?"
   
5. Overall usability
   "Which system would you prefer for teleoperation tasks?"
```

**Implementation:**
```python
# After each 60-sec trial, user fills survey:
survey = {
    'user_id': 'P001',
    'architecture': 'arch3',
    'control_rate': 500,
    'force_clarity': 4,  # 1-5 scale
    'transparency': 5,
    'stability': 4,
    'responsiveness': 5,
    'overall': 5,
    'comments': "Felt smooth and natural"
}
```

#### B. Task Performance Metrics
Have users perform specific tasks:

**Task 1: Position Matching**
- User 1 moves Motor 1 to target positions
- User 2 tries to match with Motor 2 (feeling forces only)
- Measure: Time to match, final error

**Task 2: Force Estimation**
- Apply known forces to Motor 1
- User 2 estimates force magnitude via Motor 2
- Measure: Estimation accuracy

**Task 3: Cooperative Object Manipulation**
- Both users hold motors, move "virtual object" together
- Measure: Coordination quality, time to complete

### 2. **Force/Torque Reflection Quality**

**Currently missing:** Analysis of how well forces are transmitted

**What to measure:**

#### A. Force Bandwidth
```python
# Apply sine wave force to Motor 1 at different frequencies
# Measure force felt at Motor 2
# Find frequency where response drops to -3dB

def measure_force_bandwidth(log_df):
    """
    Sweep force frequencies: 0.1, 0.5, 1, 2, 5, 10, 20 Hz
    Measure bilateral force coupling
    """
    # FFT of motor torques
    # Compute transfer function M1_torque -> M2_torque
    # Find -3dB cutoff frequency
```

#### B. Force Reflection Fidelity
```python
# Correlation between commanded torque and received torque
def force_fidelity(df):
    # When Motor 1 commands torque τ1
    # What does Motor 2 actually feel? (τ2_measured)
    
    cross_corr = np.correlate(df['torque1_cmd'], df['torque2_measured'])
    delay_samples = np.argmax(cross_corr)
    delay_ms = delay_samples / control_rate * 1000
    
    # Magnitude ratio (should be ~1.0 for perfect reflection)
    magnitude_ratio = df['torque2_measured'].std() / df['torque1_cmd'].std()
    
    return {
        'force_delay_ms': delay_ms,
        'magnitude_ratio': magnitude_ratio,
        'correlation': np.corrcoef(df['torque1_cmd'], df['torque2_measured'])[0,1]
    }
```

### 3. **Statistical Significance Testing**

**Currently missing:** Proof that differences between architectures are real

**What to add:**

```python
from scipy.stats import ttest_ind, f_oneway, mannwhitneyu

def statistical_comparison(metrics_df):
    """
    Test if architecture differences are statistically significant
    """
    results = {}
    
    # For each metric (latency, packet loss, tracking error)
    metrics_to_test = ['rtt_mean_ms', 'loss_rate_percent', 'pos_rms_error_rad']
    
    for metric in metrics_to_test:
        # Extract data for each architecture
        arch1_data = metrics_df[metrics_df['architecture']=='arch1'][metric].dropna()
        arch2_data = metrics_df[metrics_df['architecture']=='arch2'][metric].dropna()
        arch3_data = metrics_df[metrics_df['architecture']=='arch3'][metric].dropna()
        
        # ANOVA test (are means different?)
        f_stat, p_value = f_oneway(arch1_data, arch2_data, arch3_data)
        
        results[metric] = {
            'F_statistic': f_stat,
            'p_value': p_value,
            'significant': p_value < 0.05,
            'interpretation': 'Significant difference' if p_value < 0.05 else 'No significant difference'
        }
        
        # Pairwise t-tests
        t12, p12 = ttest_ind(arch1_data, arch2_data)
        t13, p13 = ttest_ind(arch1_data, arch3_data)
        t23, p23 = ttest_ind(arch2_data, arch3_data)
        
        results[f'{metric}_pairwise'] = {
            'arch1_vs_arch2': {'t': t12, 'p': p12, 'sig': p12 < 0.05},
            'arch1_vs_arch3': {'t': t13, 'p': p13, 'sig': p13 < 0.05},
            'arch2_vs_arch3': {'t': t23, 'p': p23, 'sig': p23 < 0.05}
        }
    
    return results

# In paper: "Architecture 3 shows significantly lower latency than Architecture 2 
#            (t=4.52, p<0.001), supporting our hypothesis that..."
```

### 4. **Power Consumption Analysis**

**Why it matters:** ESP32 is battery-powered, efficiency matters

**What to measure:**

```python
def power_analysis():
    """
    Measure power consumption of each architecture
    """
    # Use power meter or current sensor on ESP32s
    
    metrics = {
        'esp32_idle_ma': 80,      # Baseline
        'esp32_tx_peak_ma': 240,  # During transmission
        'esp32_rx_peak_ma': 95,   # During reception
        'pc_wifi_power_w': 2.5,   # WiFi dongle power (arch3)
        'usb_gateway_ma': 150     # Gateway ESP32 (arch2)
    }
    
    # Estimate average power per architecture
    # Arch1: 2 ESP32s only
    # Arch2: 3 ESP32s + PC
    # Arch3: 2 ESP32s + PC WiFi
    
    # Energy efficiency = performance / power
```

### 5. **Robustness Analysis**

**What to measure:**

#### A. Graceful Degradation
```python
def test_degradation():
    """
    How does system perform when conditions worsen?
    """
    scenarios = {
        'normal': {'wifi_interference': 'low', 'distance': '1m'},
        'moderate': {'wifi_interference': 'medium', 'distance': '5m'},
        'severe': {'wifi_interference': 'high', 'distance': '10m'},
        'extreme': {'wifi_interference': 'very_high', 'distance': '15m'}
    }
    
    # For each scenario:
    # - Measure packet loss increase
    # - Check if system stays stable
    # - Measure performance degradation curve
    
    # Good system: Graceful degradation (smooth curve)
    # Bad system: Cliff degradation (sudden failure)
```

#### B. Recovery from Failures
```python
def test_recovery():
    """
    What happens when communication fails temporarily?
    """
    # Simulate failures:
    # 1. Complete packet loss for 100ms, 500ms, 1s
    # 2. One ESP32 reboot
    # 3. WiFi channel switch
    
    # Measure:
    # - Time to detect failure
    # - Time to recover
    # - Stability after recovery
```

### 6. **Comparison to Literature Baselines**

**What's missing:** How does your system compare to prior work?

**What to do:**

```python
literature_baselines = {
    'Baseline_2020_Smith': {
        'architecture': 'WiFi UDP',
        'latency_ms': 15,
        'packet_loss_pct': 10,
        'control_rate_hz': 100,
        'source': 'Smith et al. 2020'
    },
    'Baseline_2022_Lee': {
        'architecture': 'Bluetooth',
        'latency_ms': 25,
        'packet_loss_pct': 5,
        'control_rate_hz': 50,
        'source': 'Lee et al. 2022'
    }
}

# In paper:
# "Our system achieves 500 Hz control rate with 30% packet loss,
#  compared to 100 Hz at 10% loss in [Smith 2020], demonstrating
#  the effectiveness of deadline-based Kalman filtering."
```

### 7. **Scalability Analysis**

**Question:** What if you add more motors?

```python
def scalability_test():
    """
    Test with 3, 4, 5 motors simultaneously
    """
    # Measure:
    # - Packet loss vs number of motors
    # - Latency vs number of motors
    # - Maximum stable number of motors
    
    # Hypothesis:
    # Arch1 (direct): Limited (ESP32 radio congestion)
    # Arch2 (gateway): Medium (USB bandwidth)
    # Arch3 (raw WiFi): Best (commodity WiFi throughput)
```

---

## Research Paper Structure

### Title
"Comparative Analysis of ESP-NOW Bilateral Teleoperation Architectures: Performance Evaluation of Direct Peer-to-Peer, Gateway-Based, and Raw WiFi Filtering with Deadline-Based Kalman Filtering"

### Abstract (250 words)
```
Background: Wireless bilateral teleoperation requires low latency, 
            reliable communication, and real-time control processing.

Objective: Compare three ESP-NOW architectures for bilateral control.

Methods: Implemented and evaluated [1] Direct ESP32-ESP32 peer-to-peer,
         [2] USB gateway offload, [3] Raw WiFi packet filtering with
         deadline-based Kalman filtering. Measured latency, packet loss
         clustering, tracking performance, and stability across control
         rates 100-1000 Hz. N=5 trials per condition per architecture.

Results: Architecture 3 achieved X.X ms mean latency (vs Y.Y ms and Z.Z ms),
         maintained stable control at 500 Hz despite 30% packet loss via
         deadline-based Kalman filtering. Packet loss clustering analysis
         revealed Arch2 had XX% longer bursts due to USB buffering.
         Position tracking RMS error <0.1 rad for all architectures at
         optimal rates. User studies (N=10) rated Arch3 highest for
         transparency (4.2/5) and responsiveness (4.5/5).

Conclusion: Raw WiFi filtering with deadline-based Kalman provides optimal
            balance of latency, throughput, and advanced algorithm support
            for high-rate bilateral teleoperation under lossy wireless
            conditions.

Keywords: Bilateral teleoperation, ESP-NOW, Kalman filtering, wireless
          control, haptic feedback, packet loss tolerance
```

### 1. Introduction (2-3 pages)

**1.1 Motivation**
- Wireless bilateral teleoperation applications
- Challenges: latency, packet loss, compute constraints
- Research gap: No systematic comparison of ESP-NOW architectures

**1.2 Related Work**
- Bilateral teleoperation control methods
- Wireless communication for real-time control
- Kalman filtering in teleoperation systems
- ESP-NOW previous applications

**1.3 Contributions**
1. First comprehensive comparison of three ESP-NOW architectures
2. Novel deadline-based Kalman filtering for lossy wireless links
3. Packet loss clustering analysis and its impact on stability
4. Extensive experimental validation with user studies

**1.4 Paper Organization**

### 2. System Architecture (3-4 pages)

**2.1 Hardware Platform**
- ESP32 specifications
- GM8018 motors with encoders
- PC specifications, WiFi dongle

**2.2 Architecture Descriptions**

**2.2.1 Architecture 1: Direct ESP32-ESP32**
- Peer-to-peer ESP-NOW communication
- Distributed control (each ESP32 runs control loop)
- Advantages: Simplest, lowest latency
- Limitations: Compute constraints, no advanced algorithms

**2.2.2 Architecture 2: Gateway with USB Offload**
- Third ESP32 as gateway
- PC performs Kalman filtering and control computation
- Advantages: Unlimited compute
- Limitations: USB latency overhead, buffering

**2.2.3 Architecture 3: Raw WiFi Packet Filtering (Proposed)**
- WiFi dongle in monitor mode
- BPF filters for ESP-NOW packets
- Deadline-based Kalman filtering at 500 Hz
- Advantages: Low latency + advanced algorithms
- Key innovation: Guaranteed state estimates despite packet loss

**2.3 Control Algorithm**
- Bilateral impedance control
- Kalman filter equations
- **Deadline-based filtering (your unique contribution!)**

### 3. Methodology (3-4 pages)

**3.1 Experimental Setup**
- Physical setup, distances
- WiFi channel selection
- Test environment conditions

**3.2 Metrics**
- **Communication:** Latency (RTT, jitter, CDF), packet loss (rate, clustering, burst distribution)
- **Performance:** Tracking (position/velocity RMS error, bandwidth, correlation)
- **Stability:** Torque smoothness, oscillation detection
- **Subjective:** User ratings, task performance

**3.3 Experimental Protocol**
- Standardized movement sequence (120 sec)
- Control rate sweep: 100, 250, 500, 750, 1000 Hz
- N=5 trials per condition
- 10 users for subjective evaluation

**3.4 Statistical Analysis**
- ANOVA for multi-group comparison
- Pairwise t-tests
- Significance level α=0.05

### 4. Results (5-6 pages)

**4.1 Latency Analysis**
- Figure 1: Box plots + CDFs
- Mean RTT comparison table
- Jitter analysis
- **Finding:** Arch1 < Arch3 < Arch2 (as expected)

**4.2 Packet Loss Characteristics**
- Figure 2: Loss clustering analysis ⭐ **UNIQUE CONTRIBUTION**
- Loss rate vs control rate
- Burst length distribution
- Isolated vs clustered losses
- **Finding:** Arch2 has longer bursts (USB buffering)

**4.3 Tracking Performance**
- Figure 3: Position/velocity RMS error vs control rate
- Tracking bandwidth comparison
- Velocity correlation
- **Finding:** All stable at 500 Hz with Kalman; Arch3 best at 1000 Hz

**4.4 Control Stability**
- Figure 4: Torque smoothness, oscillation detection
- **Finding:** No oscillations with deadline-based Kalman

**4.5 Architecture Trade-off**
- Figure 5: Radar chart
- Multi-objective score table
- **Finding:** Arch3 optimal for high-rate control

**4.6 User Study Results**
- Table: Subjective ratings (mean ± std)
- Task performance (time, accuracy)
- **Finding:** Users prefer Arch3 (transparency + responsiveness)

**4.7 Statistical Significance**
- Table: p-values for all metrics
- **Finding:** Arch3 significantly better than Arch1/2 for latency, throughput

### 5. Discussion (3-4 pages)

**5.1 Interpretation of Results**
- Why Arch3 performs best
- Role of deadline-based Kalman filtering
- Impact of packet loss clustering on stability

**5.2 Deadline-Based Kalman Filtering**
- Why this approach works with 30% loss
- Short prediction horizon (2ms) is key
- Comparison to alternatives (wait-for-packet, last-value-hold)

**5.3 Practical Implications**
- When to use each architecture
- Design recommendations for wireless bilateral systems
- Scalability considerations

**5.4 Limitations**
- Limited to 2 motors (scalability not tested beyond hypothesis)
- Single WiFi card tested (performance may vary)
- Lab environment (not field tested)
- User study sample size (N=10)

**5.5 Future Work**
- Multi-motor scalability experiments
- Field deployment testing
- Adaptive control rate selection
- Machine learning for force prediction

### 6. Conclusion (1 page)

- Restate contributions
- Summarize key findings
- Emphasize novelty (packet loss clustering + deadline Kalman)
- Broader impact statement

---

## Checklist for Complete Research Paper

### Data Collection ✅/❌
- [ ] Architecture 1 logs (5 trials × 5 rates = 25 files)
- [ ] Architecture 2 logs (5 trials × 5 rates = 25 files)
- [✅] Architecture 3 logs (current system)
- [ ] User study data (10 users × 3 architectures = 30 surveys)
- [ ] Task performance data (position matching, force estimation)
- [ ] Power consumption measurements
- [ ] Robustness testing (degradation scenarios)

### Analysis Scripts ✅/❌
- [✅] compare_architectures.py (main comparison)
- [✅] analyze_control_rate_tradeoff.py (rate optimization)
- [✅] analyze_bilateral_logs.py (individual logs)
- [ ] statistical_significance.py (p-values, ANOVA)
- [ ] user_study_analysis.py (subjective ratings)
- [ ] force_reflection_analysis.py (bandwidth, fidelity)

### Figures ✅/❌
- [✅] Figure 1: Latency comparison
- [✅] Figure 2: Packet loss clustering ⭐
- [✅] Figure 3: Tracking performance
- [✅] Figure 4: Stability analysis
- [✅] Figure 5: Architecture radar chart
- [ ] Figure 6: User study results
- [ ] Figure 7: Force reflection bandwidth
- [ ] Figure 8: Robustness/degradation curves

### Tables ✅/❌
- [✅] Table 1: Architecture metric comparison
- [ ] Table 2: Statistical significance (p-values)
- [ ] Table 3: User study ratings
- [ ] Table 4: Comparison to literature baselines
- [ ] Table 5: Computational performance

### Writing ✅/❌
- [ ] Abstract (250 words)
- [ ] Introduction (with literature review)
- [ ] Methodology (reproducible protocol)
- [ ] Results (objective data presentation)
- [ ] Discussion (interpretation + limitations)
- [ ] Conclusion

---

## Priority Order (What to Do Next)

### 🔴 **HIGH PRIORITY** (Do these first!)

1. **Run experiments for Architecture 1 & 2**
   - Need comparison data to make claims
   - At least 5 trials at 500 Hz for each

2. **Add statistical significance testing**
   - Currently missing from analysis
   - Reviewers will require this

3. **User study (even if small N=5-10)**
   - Technical metrics aren't enough
   - Subjective evaluation is critical for bilateral work

### 🟡 **MEDIUM PRIORITY**

4. **Force reflection analysis**
   - Bandwidth, fidelity, delay
   - Shows quality of haptic feedback

5. **Robustness testing**
   - Graceful degradation curves
   - Shows system is practical

6. **Literature comparison table**
   - Contextualizes your contribution
   - Shows you're better than prior work

### 🟢 **NICE TO HAVE**

7. **Power consumption**
   - Good for completeness
   - Not critical for paper acceptance

8. **Scalability analysis**
   - Shows future potential
   - Can be "future work" if time limited

---

## Quick Win: Minimum Viable Paper

If time is limited, you can publish with:
- ✅ Architecture 3 (your main system) - DONE
- ⚠️ Literature baseline comparison (instead of implementing Arch1/2)
- ⚠️ Small user study (N=5) rating transparency
- ✅ Comprehensive technical metrics - DONE
- ⚠️ Statistical tests on your Arch3 data (control rate comparison)

**This would still be publishable** as:
"High-Rate Wireless Bilateral Teleoperation via Deadline-Based Kalman Filtering: 
 An ESP-NOW Implementation with Packet Loss Tolerance Analysis"

Focus on your **unique contributions**:
1. Deadline-based Kalman (handles 30% loss at 500 Hz)
2. Packet loss clustering analysis
3. Extensive characterization of single system

Instead of comparison paper, make it a **system paper** with deep analysis!
