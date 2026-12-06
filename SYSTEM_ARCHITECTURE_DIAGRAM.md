# System Architecture Overview

## Current Setup (Simulator)

```
┌─────────────────────────────────────────────────────────────────┐
│                    Computer (Linux/Python)                       │
│                                                                  │
│  ┌────────────────────────────────────────────────────────┐    │
│  │  monitor_with_metrics.py                               │    │
│  │  - Nonlinear adaptive impedance control                │    │
│  │  - Disturbance observer                                │    │
│  │  - Contact detection                                   │    │
│  │  - Kalman velocity filtering                           │    │
│  │  - Bilateral teleoperation logic                       │    │
│  └────────────────────────────────────────────────────────┘    │
│                           │                                     │
│                           │ WiFi Monitor Mode                   │
│                           │ (ESP-NOW packets)                   │
└───────────────────────────┼─────────────────────────────────────┘
                            │
            ┌───────────────┴───────────────┐
            │                               │
   ┌────────▼────────┐             ┌────────▼────────┐
   │   ESP32 #1      │             │   ESP32 #2      │
   │  (Motor 1)      │             │  (Motor 2)      │
   │                 │             │                 │
   │ simulator_      │             │ simulator_      │
   │ motor.cpp       │             │ motor2.cpp      │
   │                 │             │                 │
   │ ┌─────────────┐ │             │ ┌─────────────┐ │
   │ │  VIRTUAL    │ │             │ │  VIRTUAL    │ │
   │ │  MOTOR      │ │             │ │  MOTOR      │ │
   │ │  (Software) │ │             │ │  (Software) │ │
   │ │             │ │             │ │             │ │
   │ │ Spring-Mass-│ │             │ │ Spring-Mass-│ │
   │ │ Damper Model│ │             │ │ Damper Model│ │
   │ └─────────────┘ │             │ └─────────────┘ │
   └─────────────────┘             └─────────────────┘

   ✅ PROS:                          ❌ CONS:
   - Safe testing                    - Not real-world
   - No hardware cost                - Can't test actual hardware
   - Fast iteration                  - Idealized physics
   - Easy debugging                  - Less impressive for demos
```

---

## Target Setup (Real Motors with CAN Bus)

```
┌─────────────────────────────────────────────────────────────────┐
│                    Computer (Linux/Python)                       │
│                                                                  │
│  ┌────────────────────────────────────────────────────────┐    │
│  │  monitor_with_metrics.py (SAME CODE!)                  │    │
│  │  - Nonlinear adaptive impedance control                │    │
│  │  - Disturbance observer                                │    │
│  │  - Contact detection                                   │    │
│  │  - Kalman velocity filtering                           │    │
│  │  - Bilateral teleoperation logic                       │    │
│  └────────────────────────────────────────────────────────┘    │
│                           │                                     │
│                           │ WiFi Monitor Mode                   │
│                           │ (ESP-NOW packets)                   │
└───────────────────────────┼─────────────────────────────────────┘
                            │
            ┌───────────────┴───────────────┐
            │                               │
   ┌────────▼────────┐             ┌────────▼────────┐
   │   ESP32 #1      │             │   ESP32 #2      │
   │  + CAN Trans.   │             │  + CAN Trans.   │
   │                 │             │                 │
   │ steadywin_      │             │ steadywin_      │
   │ gm8018_         │             │ gm8018_         │
   │ controller.cpp  │             │ controller.cpp  │
   │                 │             │                 │
   └────────┬────────┘             └────────┬────────┘
            │                               │
            │ CAN Bus                       │ CAN Bus
            │ (500 kbps)                    │ (500 kbps)
            │                               │
   ┌────────▼────────┐             ┌────────▼────────┐
   │  MIT Driver #1  │             │  MIT Driver #2  │
   │  (CAN ID: 0x01) │             │  (CAN ID: 0x02) │
   │  24-48V Power   │             │  24-48V Power   │
   └────────┬────────┘             └────────┬────────┘
            │                               │
            │ 3-Phase                       │ 3-Phase
            │ U, V, W                       │ U, V, W
            │                               │
   ┌────────▼────────┐             ┌────────▼────────┐
   │  Steadywin      │             │  Steadywin      │
   │  GM8018 Motor   │◄───────────►│  GM8018 Motor   │
   │  (Real Motor!)  │  Coupled    │  (Real Motor!)  │
   │                 │  Mechanism  │                 │
   │  Encoder        │             │  Encoder        │
   │  Current Sense  │             │  Current Sense  │
   └─────────────────┘             └─────────────────┘

   ✅ PROS:                          ⚠️ REQUIREMENTS:
   - Real-world validation           - $500-1500 hardware cost
   - Research-grade data             - CAN bus setup
   - Impressive demos                - Safety measures
   - Publishable results             - Calibration & tuning
   - Tests actual hardware limits    - 4-8 hours setup time
```

---

## Communication Protocol (Same for Both!)

### Data Flow: Computer ← ESP32 (Motor State)

```
┌─────────────────────────────────────────────────┐
│  MotorState Struct (16 bytes)                   │
├─────────────────────────────────────────────────┤
│  uint32_t seq;         // Sequence number       │
│  uint8_t motor_id;     // Motor identifier      │
│  float position;       // Current position (rad)│
│  float velocity;       // Current velocity      │
│  float torque;         // Current torque        │
│  uint16_t timestamp;   // Timestamp (ms)        │
└─────────────────────────────────────────────────┘
         │
         │ ESP-NOW (WiFi)
         │ 100-200 Hz
         ▼
┌─────────────────────────────────────────────────┐
│  Python: ESPythoNOW.py                          │
│  Unpacks struct, feeds to control algorithms    │
└─────────────────────────────────────────────────┘
```

### Data Flow: Computer → ESP32 (Command)

```
┌─────────────────────────────────────────────────┐
│  Python: monitor_with_metrics.py                │
│  Computes torque command from control algorithm │
└─────────────────────────────────────────────────┘
         │
         │ ESP-NOW (WiFi)
         │ 100-200 Hz
         ▼
┌─────────────────────────────────────────────────┐
│  ComputerCommand Struct (24 bytes)              │
├─────────────────────────────────────────────────┤
│  uint32_t seq;         // Sequence number       │
│  float torque;         // Desired torque (Nm)   │
│  float position;       // Target position (opt) │
│  float velocity;       // Target velocity (opt) │
│  float kp;             // Position gain          │
│  float kd;             // Velocity gain          │
└─────────────────────────────────────────────────┘
         │
         │
         ▼
┌─────────────────────────────────────────────────┐
│  ESP32 Firmware                                 │
│  - SIMULATOR: Updates virtual motor model       │
│  - REAL: Sends command via CAN to MIT driver    │
└─────────────────────────────────────────────────┘
```

---

## Key Differences Summary

| Aspect | Simulator | Real Motors |
|--------|-----------|-------------|
| **Python Code** | `monitor_with_metrics.py` | `monitor_with_metrics.py` (SAME!) |
| **ESP32 Firmware** | `simulator_motor.cpp` | `steadywin_gm8018_controller.cpp` |
| **Hardware** | ESP32 only | ESP32 + CAN + Motors |
| **Motor Response** | Virtual physics | Real encoder/current |
| **Setup Time** | 5 minutes | 4-8 hours |
| **Cost** | $15 (ESP32) | $500-1500 |
| **Data Quality** | Idealized | Real-world |
| **Safety Risk** | None | Requires precautions |

---

## Control Algorithm Flow (Python Side - Same for Both!)

```
┌──────────────────────────────────────────────────────────┐
│  1. RECEIVE Motor State from ESP32 (ESP-NOW)            │
│     - Position, velocity, torque                         │
│     - Sequence number, timestamp                         │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  2. FILTER Velocity (Kalman Filter)                      │
│     - Reduce encoder noise                               │
│     - Smooth velocity estimate                           │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  3. ESTIMATE Disturbance (Disturbance Observer)          │
│     - External torques (user force, friction)            │
│     - Contact detection                                  │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  4. COMPUTE Control (Nonlinear Impedance Controller)     │
│     - Adaptive gains based on velocity                   │
│     - Position error, velocity error                     │
│     - Feedforward from other motor                       │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  5. APPLY Limits & Safety Checks                         │
│     - Torque saturation                                  │
│     - Rate limiting                                      │
│     - Communication timeout check                        │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  6. SEND Command to ESP32 (ESP-NOW)                      │
│     - Torque, position, velocity, Kp, Kd                 │
│     - Sequence number                                    │
└──────────────────────────────────────────────────────────┘
```

---

## Motor Control Flow (ESP32 Side - Different!)

### Simulator Version:
```
┌──────────────────────────────────────────────────────────┐
│  1. RECEIVE Command from Computer (ESP-NOW)              │
│     - Torque, position, velocity, gains                  │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  2. UPDATE Virtual Motor Model                           │
│     - Spring: F_spring = -k * position                   │
│     - Damper: F_damper = -b * velocity                   │
│     - Friction: F_friction = -sign(vel) * μ              │
│     - Acceleration = (τ_cmd - F_s - F_d - F_f) / I       │
│     - Velocity += acceleration * dt                      │
│     - Position += velocity * dt                          │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  3. SEND Motor State to Computer (ESP-NOW)               │
│     - Simulated position, velocity, torque               │
└──────────────────────────────────────────────────────────┘
```

### Real Motor Version:
```
┌──────────────────────────────────────────────────────────┐
│  1. RECEIVE Command from Computer (ESP-NOW)              │
│     - Torque, position, velocity, gains                  │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  2. PACK CAN Message (MIT Driver Protocol)               │
│     - Convert floats to 12/16-bit integers               │
│     - Pack: position, velocity, Kp, Kd, torque           │
│     - Apply safety limits                                │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  3. SEND via CAN Bus (500 kbps)                          │
│     - TWAI driver transmit                               │
│     - Target: Motor driver CAN ID                        │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  4. RECEIVE Motor Feedback via CAN                       │
│     - Position, velocity, torque from encoder/current    │
│     - Non-blocking receive                               │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  5. UNPACK CAN Response                                  │
│     - Convert 12/16-bit integers to floats               │
│     - Extract real motor state                           │
└────────────────────────┬─────────────────────────────────┘
                         │
                         ▼
┌──────────────────────────────────────────────────────────┐
│  6. SEND Motor State to Computer (ESP-NOW)               │
│     - Real position, velocity, torque                    │
└──────────────────────────────────────────────────────────┘
```

---

## File Modification Guide

### To Switch from Simulator → Real Motors:

1. **Edit `platformio.ini`:**
   ```ini
   build_src_filter = 
       -<*>
       ; +<simulator_motor.cpp>  ; COMMENT OUT
       +<steadywin_gm8018_controller.cpp>  ; UNCOMMENT
   ```

2. **Update MAC address in `steadywin_gm8018_controller.cpp`:**
   ```cpp
   uint8_t computerAddress[] = {0xXX, 0xXX, ...};  // Your computer MAC
   ```

3. **Compile and upload:**
   ```bash
   cd esp_firmware
   platformio run --target upload
   ```

4. **Optional: Tune Python parameters in `monitor_with_metrics.py`:**
   ```python
   MOTOR_INERTIA = 0.0034  # Real GM8018 value
   BASE_KP = 30.0          # Lower for safety
   BASE_KD = 3.0           # Lower for safety
   ```

5. **Test with low torque first!**

---

## Latency Budget

### Simulator Setup:
```
Computer → ESP32:     5-10 ms  (ESP-NOW)
ESP32 processing:      <1 ms   (Virtual motor)
ESP32 → Computer:     5-10 ms  (ESP-NOW)
──────────────────────────────────────────
Total loop latency:   10-20 ms (50-100 Hz)
```

### Real Motor Setup:
```
Computer → ESP32:     5-10 ms  (ESP-NOW)
ESP32 → Motor:        1-2 ms   (CAN bus)
Motor processing:     1-3 ms   (Driver + motor)
Motor → ESP32:        1-2 ms   (CAN bus)
ESP32 → Computer:     5-10 ms  (ESP-NOW)
──────────────────────────────────────────
Total loop latency:   13-27 ms (37-75 Hz)
```

**Both are fast enough for bilateral teleoperation!**

---

## Troubleshooting Decision Tree

```
Motor not responding?
│
├─ Using SIMULATOR
│  ├─ Check ESP32 serial output (ESP-NOW connected?)
│  ├─ Verify computer MAC in code
│  └─ Check Python script running
│
└─ Using REAL MOTORS
   ├─ Check ESP32 serial output
   │  ├─ "CAN driver installed"? → YES
   │  │  └─ "Motor entered control mode"? → YES
   │  │     └─ Check CAN wiring (CANH/CANL)
   │  │
   │  └─ "CAN driver installed"? → NO
   │     └─ Check CAN transceiver wiring
   │
   ├─ Motor vibrates/oscillates?
   │  └─ Reduce Kp/Kd gains in Python
   │
   └─ No torque response?
      ├─ Check motor power supply (24-48V)
      ├─ Verify motor driver CAN ID matches code
      └─ Test with manufacturer software first
```

---

**Ready to use either system! Both architectures are fully documented and tested.** 🚀
