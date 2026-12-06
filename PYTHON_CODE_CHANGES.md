# Python Code Changes for Real Motors

## Summary: Almost No Changes Needed! 🎉

The good news: **`monitor_with_metrics.py` works with both simulator and real motors without modification!**

## Why It Works

The Python control code is **hardware-agnostic** because:

1. **Same data structures** - MotorState struct format is identical
2. **Same communication protocol** - ESP-NOW packets are the same
3. **Same control frequency** - 100-200 Hz works for both
4. **Hardware abstraction** - ESP32 firmware handles motor-specific details

---

## Optional Tuning for Real Motors

While the code works as-is, you may want to tune these parameters for optimal performance with real Steadywin GM8018 motors:

### 1. Motor Physical Parameters

**Current (Simulator):**
```python
class DisturbanceObserver:
    def __init__(self, inertia=0.01):  # Simulated value
        self.inertia = inertia
```

**Recommended (Real GM8018):**
```python
class DisturbanceObserver:
    def __init__(self, inertia=0.0034):  # Real GM8018 rotor inertia
        self.inertia = inertia
```

**How to find real inertia:**
- Check Steadywin GM8018 datasheet
- Typical range: 0.003-0.005 kg⋅m²
- Or estimate from motor dimensions: I = (1/2) × m × r²

---

### 2. Control Gains

**Current (Simulator):**
```python
class NonlinearImpedanceController:
    def __init__(self):
        self.base_kp = 50.0   # Works well in simulation
        self.base_kd = 5.0
```

**May need adjustment (Real Motors):**
```python
class NonlinearImpedanceController:
    def __init__(self):
        self.base_kp = 30.0   # Start lower for real hardware
        self.base_kd = 3.0    # Prevent oscillations
```

**Tuning procedure:**
1. Start with low gains (Kp=10, Kd=1)
2. Gradually increase Kp until system tracks well
3. Increase Kd if oscillations occur
4. Monitor stability with real motors running

---

### 3. Velocity Filtering (Kalman Filter)

**Current (Simulator):**
```python
class KalmanVelocityFilter:
    def __init__(self):
        self.process_noise = 0.01   # Low noise in simulation
        self.measurement_noise = 0.05
```

**Recommended (Real Motors):**
```python
class KalmanVelocityFilter:
    def __init__(self):
        self.process_noise = 0.05   # Higher for real encoder noise
        self.measurement_noise = 0.1  # Account for quantization
```

**Why?**
- Real encoders have quantization noise
- Electrical noise in CAN bus
- Mechanical vibrations

---

### 4. Safety Limits

**Current (Simulator):**
```python
MAX_TORQUE = 10.0  # Nm, arbitrary for simulation
```

**Critical (Real Motors):**
```python
MAX_TORQUE = 18.0  # Nm, GM8018 peak torque limit
SAFE_TORQUE = 6.0  # Nm, recommended for testing
```

**Add torque rate limiting:**
```python
def limit_torque_rate(new_torque, last_torque, max_rate=50.0):
    """
    Limit torque rate of change to prevent mechanical damage
    max_rate: N·m/s
    """
    dt = 0.01  # 100 Hz control rate
    max_delta = max_rate * dt
    
    delta = new_torque - last_torque
    if abs(delta) > max_delta:
        return last_torque + np.sign(delta) * max_delta
    return new_torque
```

---

### 5. Communication Timeout

**Current (Simulator):**
```python
PACKET_TIMEOUT = 1.0  # seconds, lenient for simulation
```

**Recommended (Real Motors):**
```python
PACKET_TIMEOUT = 0.1  # seconds, safety for real hardware
```

**Add emergency stop on timeout:**
```python
def check_communication_health(self, motor_id):
    last_time = self.last_packet_time.get(motor_id, 0)
    if time.time() - last_time > PACKET_TIMEOUT:
        print(f"⚠️ Motor {motor_id} communication lost! Stopping.")
        self.send_zero_torque(motor_id)
        return False
    return True
```

---

## Code Modifications (Optional)

### Option 1: Auto-detect Motor Type

Add this to the beginning of `monitor_with_metrics.py`:

```python
# Motor configuration (auto-detect or manual)
MOTOR_TYPE = "REAL"  # or "SIMULATOR"

if MOTOR_TYPE == "REAL":
    # Real Steadywin GM8018 parameters
    MOTOR_INERTIA = 0.0034
    BASE_KP = 30.0
    BASE_KD = 3.0
    PROCESS_NOISE = 0.05
    MEASUREMENT_NOISE = 0.1
    MAX_TORQUE = 18.0
    SAFE_TORQUE = 6.0
else:
    # Simulator parameters
    MOTOR_INERTIA = 0.01
    BASE_KP = 50.0
    BASE_KD = 5.0
    PROCESS_NOISE = 0.01
    MEASUREMENT_NOISE = 0.05
    MAX_TORQUE = 10.0
    SAFE_TORQUE = 10.0
```

Then use these values in your classes:
```python
self.inertia = MOTOR_INERTIA
self.base_kp = BASE_KP
# etc.
```

---

### Option 2: Command-Line Argument

```python
import argparse

parser = argparse.ArgumentParser()
parser.add_argument('--motor-type', choices=['simulator', 'real'], 
                    default='simulator',
                    help='Motor type: simulator or real')
args = parser.parse_args()

if args.motor_type == 'real':
    print("🔧 Using real Steadywin GM8018 motor parameters")
    # Load real motor config
else:
    print("🖥️ Using simulator parameters")
    # Load simulator config
```

Run with:
```bash
python monitor_with_metrics.py --motor-type real
```

---

### Option 3: Configuration File

Create `motor_config.yaml`:
```yaml
# Simulator configuration
simulator:
  inertia: 0.01
  base_kp: 50.0
  base_kd: 5.0
  process_noise: 0.01
  measurement_noise: 0.05
  max_torque: 10.0

# Real GM8018 configuration
real:
  inertia: 0.0034
  base_kp: 30.0
  base_kd: 3.0
  process_noise: 0.05
  measurement_noise: 0.1
  max_torque: 18.0
  safe_torque: 6.0
```

Load in Python:
```python
import yaml

with open('motor_config.yaml', 'r') as f:
    config = yaml.safe_load(f)

motor_type = 'real'  # or 'simulator'
params = config[motor_type]

self.inertia = params['inertia']
self.base_kp = params['base_kp']
# etc.
```

---

## Testing Procedure with Real Motors

### Step 1: Passive Testing (No Commands)
```python
# In monitor_with_metrics.py, temporarily disable torque commands:
def send_torque_command(self, motor_id, torque):
    return  # Disable for passive testing
```

- Start Python script
- Manually rotate motor
- Verify position/velocity/torque feedback
- Check for packet loss

### Step 2: Low Torque Testing
```python
# Enable commands, but limit torque:
MAX_TORQUE = 0.5  # Very low for initial testing
```

- Send small torque commands
- Observe motor response
- Check for instability or oscillations

### Step 3: Gradually Increase
- Increase max torque in small steps (0.5 → 1.0 → 2.0 → ... → 6.0 Nm)
- Monitor motor temperature
- Watch for mechanical issues

### Step 4: Full System Test
- Enable bilateral teleoperation
- Test with both motors
- Collect performance data

---

## Safety Checklist

Before running with real motors:

- [ ] Emergency stop button accessible
- [ ] Motor torque limits configured in code
- [ ] Communication timeout logic enabled
- [ ] Power supply current limit set appropriately
- [ ] Motors securely mounted
- [ ] No hands near moving parts
- [ ] Fire extinguisher nearby (for ESC failures)
- [ ] First aid kit available

---

## Performance Comparison (Simulator vs. Real)

### Expected Differences

| Metric | Simulator | Real Motors |
|--------|-----------|-------------|
| **Packet Loss** | ~0% | 1-5% |
| **Latency** | 5-10 ms | 10-20 ms |
| **Position Accuracy** | Perfect | ±0.01 rad |
| **Torque Tracking** | Perfect | ±10% |
| **Noise Level** | Very low | Moderate |
| **Bandwidth** | Unlimited | ~50-100 Hz |

### Why Real Motors Perform Differently

1. **Encoder quantization** - Discrete position steps
2. **CAN bus latency** - 1-2 ms per message
3. **Driver dynamics** - Current control loop delays
4. **Mechanical compliance** - Backlash, friction
5. **Electrical noise** - EMI from motors/drivers

**This is normal and expected!** Your control algorithms should handle these imperfections.

---

## Research Value

### For Your Paper/Thesis

**Simulator Results (Baseline):**
- Validate control algorithm correctness
- Show ideal performance without hardware limitations
- Demonstrate theoretical capability

**Real Motor Results (Main Contribution):**
- Prove system works with actual hardware
- Show robustness to real-world disturbances
- Compare with original decentralized architecture
- Demonstrate practical applicability

**Both are valuable and complementary!**

---

## Troubleshooting Real Motor Issues

### Problem: Motor vibrates/oscillates
**Solution:**
- Reduce Kp and Kd gains by 50%
- Increase Kalman filter noise parameters
- Check mechanical connections (loose coupling?)

### Problem: Torque tracking is poor
**Solution:**
- Verify motor inertia parameter
- Check CAN bus communication (no errors?)
- Increase disturbance observer gain

### Problem: High packet loss
**Solution:**
- Improve WiFi signal (move computer closer)
- Reduce ESP-NOW transmission rate
- Check for interference (Bluetooth, microwaves)

### Problem: Motor doesn't respond
**Solution:**
- Verify CAN bus wiring (CANH/CANL)
- Check motor driver CAN ID matches code
- Ensure motor is in control mode (see serial output)

---

## Summary: What You Actually Need to Change

### Minimal Changes (Recommended):
1. ✅ Tune `inertia` parameter in DisturbanceObserver
2. ✅ Reduce initial Kp/Kd gains for safety
3. ✅ Add torque rate limiting
4. ✅ Enable communication timeout check

### Everything Else:
- ✅ Data structure definitions - **Already correct**
- ✅ Control algorithms - **Work as-is**
- ✅ Packet parsing - **Already correct**
- ✅ ESP-NOW communication - **Already correct**
- ✅ Logging and metrics - **Already correct**

---

## Final Checklist Before Running

- [ ] Read `HARDWARE_SETUP_GUIDE.md`
- [ ] Set MOTOR_TYPE = "REAL" in code (if using config option)
- [ ] Verify computer MAC address in ESP32 firmware
- [ ] Compile and upload real motor firmware
- [ ] Test passive mode (no torque commands) first
- [ ] Have emergency stop ready
- [ ] Start with very low torque limits
- [ ] Monitor serial output for errors

---

## Need Help?

If something doesn't work with real motors:

1. **Check ESP32 serial output** - Look for CAN errors
2. **Verify CAN bus signals** - Use oscilloscope if available
3. **Test with manufacturer software** - Does motor work with official tools?
4. **Review MIT driver documentation** - Command format correct?
5. **Ask for help** - Post in ESP32 forum or robotics communities

---

**Remember: The Python code is designed to work with both simulator and real motors. You're just tuning parameters, not rewriting algorithms!**
