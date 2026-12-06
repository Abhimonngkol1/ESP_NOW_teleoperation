# Hardware Setup Guide: Steadywin GM8018 Motors with MIT Drivers

## Overview
This guide covers the complete hardware setup for controlling **Steadywin GM8018 motors** with **MIT motor drivers** using an **ESP32** via **CAN bus**.

---

## Hardware Components Required

### Motors & Drivers
- **Steadywin GM8018** brushless motors (x2 for bilateral teleoperation)
- **MIT Motor Drivers** (compatible with Steadywin GM8018, with CAN bus interface)
- Motor specifications:
  - Rated torque: 4-6 Nm
  - Peak torque: ~18 Nm
  - Rated speed: 100-200 RPM
  - Voltage: 24V-48V DC
  - Communication: CAN bus (500 kbps default)

### Microcontroller
- **ESP32** board (any variant with TWAI/CAN support)
  - Recommended: ESP32-WROOM, ESP32-C3, or Seeed XIAO ESP32C3
  - Must have GPIO pins for CAN TX/RX

### CAN Bus Transceiver
- **MCP2551** or **SN65HVD230** CAN transceiver module
  - Converts ESP32 logic level (3.3V) to CAN bus differential signals
  - Required for robust CAN communication

### Power Supply
- **24V-48V DC power supply** for motors (check motor/driver datasheet)
  - Recommended: 24V 10A switching power supply
- **5V power supply** for ESP32 (USB or external)

### Cables & Connectors
- **CAN bus cable** (twisted pair, shielded recommended)
- **120Ω termination resistors** (x2, one at each end of CAN bus)
- **Motor phase wires** (pre-attached to Steadywin GM8018)
- **Power cables** (appropriate gauge for motor current)

### Optional
- Emergency stop button
- Current/voltage monitoring circuit
- Status LEDs

---

## Wiring Diagram

```
┌─────────────────────────────────────────────────────────────────┐
│                      Computer (Python Control)                   │
│                         WiFi (ESP-NOW)                           │
└─────────────────────────────┬───────────────────────────────────┘
                              │
                              │ (Wireless)
                              │
┌─────────────────────────────▼───────────────────────────────────┐
│                         ESP32 Board                              │
│  ┌──────────────────────────────────────────────────┐           │
│  │  GPIO 5 (TX) ──► CAN Transceiver TX              │           │
│  │  GPIO 4 (RX) ◄── CAN Transceiver RX              │           │
│  │  GND         ──► CAN Transceiver GND             │           │
│  │  3.3V        ──► CAN Transceiver VCC             │           │
│  └──────────────────────────────────────────────────┘           │
└─────────────────────────────┬───────────────────────────────────┘
                              │
                              │ (3.3V Logic)
                              │
┌─────────────────────────────▼───────────────────────────────────┐
│                   CAN Transceiver (MCP2551)                      │
│  ┌──────────────────────────────────────────────────┐           │
│  │  CANH ───────────────────────────► CANH          │           │
│  │  CANL ───────────────────────────► CANL          │           │
│  └──────────────────────────────────────────────────┘           │
└─────────────────────────────┬───────────────────────────────────┘
                              │
                              │ (CAN Bus Differential Signals)
                              │
        ┌─────────────────────┴───────────────────────┐
        │                                             │
┌───────▼────────────────┐                  ┌─────────▼──────────────┐
│  MIT Driver #1         │                  │  MIT Driver #2         │
│  (Motor 1, ID=0x01)    │                  │  (Motor 2, ID=0x02)    │
│  ┌──────────────────┐  │                  │  ┌──────────────────┐  │
│  │  CAN H/L         │  │                  │  │  CAN H/L         │  │
│  │  Power (24-48V)  │  │                  │  │  Power (24-48V)  │  │
│  │  Motor Phases    │  │                  │  │  Motor Phases    │  │
│  └──────────────────┘  │                  │  └──────────────────┘  │
└────────┬───────────────┘                  └────────┬───────────────┘
         │                                           │
         │                                           │
   ┌─────▼──────┐                              ┌────▼───────┐
   │  Motor 1   │                              │  Motor 2   │
   │ (GM8018)   │                              │ (GM8018)   │
   └────────────┘                              └────────────┘
```

---

## Pin Connections

### ESP32 to CAN Transceiver
| ESP32 Pin | CAN Transceiver Pin | Notes |
|-----------|---------------------|-------|
| GPIO 5    | TX                  | CAN transmit (configurable in code) |
| GPIO 4    | RX                  | CAN receive (configurable in code) |
| 3.3V      | VCC                 | Power supply |
| GND       | GND                 | Ground |

### CAN Transceiver to Motor Drivers
| Transceiver Pin | Driver 1 | Driver 2 | Notes |
|-----------------|----------|----------|-------|
| CANH            | CANH     | CANH     | High signal (twisted pair) |
| CANL            | CANL     | CANL     | Low signal (twisted pair) |

**Important:** Add 120Ω termination resistor between CANH and CANL at **both ends** of the CAN bus (first driver and last driver).

### Power Connections
1. **Motor Driver Power:**
   - Connect 24V-48V power supply to driver power input
   - **Common ground** for all drivers and power supplies
   
2. **ESP32 Power:**
   - 5V via USB or external regulator
   - Separate from motor power (use optoisolation if needed)

3. **Motor Phase Wires:**
   - Connect GM8018 motor phases (U, V, W) to driver outputs
   - Pre-wired on Steadywin motors (usually labeled)

---

## CAN Bus Configuration

### 1. Set Motor Driver CAN IDs
Each MIT driver must have a **unique CAN ID**:
- Motor 1: ID = `0x01`
- Motor 2: ID = `0x02`

**How to set CAN ID:**
1. Connect driver to computer via USB (if available) or use CAN config tool
2. Use MIT driver configuration software or serial commands
3. Save ID to driver's non-volatile memory

### 2. CAN Bus Termination
- Add **120Ω resistor** between CANH and CANL at **first driver**
- Add **120Ω resistor** between CANH and CANL at **last driver**
- Total bus impedance should be ~60Ω

### 3. CAN Bus Speed
- Default: **500 kbps** (configured in ESP32 code)
- Must match driver settings (check driver datasheet)

---

## Software Configuration

### 1. Update ESP32 Code
In `steadywin_gm8018_controller.cpp`, update:

```cpp
// Set your computer's MAC address (from Python script)
uint8_t computerAddress[] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};

// Adjust CAN pins for your ESP32 board
#define CAN_TX_PIN GPIO_NUM_5
#define CAN_RX_PIN GPIO_NUM_4

// Set motor CAN IDs (must match driver configuration)
#define MOTOR_1_CAN_ID 0x01
#define MOTOR_2_CAN_ID 0x02
```

### 2. Update PlatformIO Configuration
Edit `platformio.ini`:

```ini
[env:seeed_xiao_esp32c3]
platform = espressif32
board = seeed_xiao_esp32c3  ; or your ESP32 board
framework = arduino
upload_port = COM6  ; Your serial port
monitor_speed = 115200
build_src_filter = 
    -<*>
    +<steadywin_gm8018_controller.cpp>  ; Use real motor controller
```

### 3. Compile and Upload
```bash
cd esp_firmware
platformio run --target upload
platformio device monitor
```

---

## Testing Procedure

### Step 1: Power-On Test (No Communication)
1. Power on motor drivers (no ESP32 connected yet)
2. Check driver status LEDs (should show standby/idle)
3. Verify no errors or faults

### Step 2: CAN Bus Test (ESP32 + Drivers)
1. Connect ESP32 to CAN transceiver
2. Upload `steadywin_gm8018_controller.cpp`
3. Open serial monitor
4. Expected output:
   ```
   ESP32 MAC Address: XX:XX:XX:XX:XX:XX
   CAN driver installed
   CAN driver started
   Entering motor control mode...
   Motor 1 entered control mode
   System ready!
   ```

### Step 3: Motor Control Test (ESP32 + Python)
1. Start Python control script:
   ```bash
   cd computer_monitor
   python monitor_with_metrics.py
   ```
2. Observe motor state messages
3. Send test commands (small torque values first)

### Step 4: Safety Checks
- [ ] Emergency stop button works
- [ ] Motors respond to torque commands
- [ ] Position/velocity feedback is accurate
- [ ] No CAN bus errors or timeouts

---

## Troubleshooting

### Problem: No CAN communication
**Solutions:**
- Check CAN transceiver wiring (TX/RX swapped?)
- Verify 120Ω termination resistors at both ends
- Check CAN bus speed matches driver (500 kbps)
- Measure CANH/CANL voltage (should be ~2.5V idle, differential signals when active)

### Problem: Motor doesn't respond
**Solutions:**
- Verify driver CAN ID matches code (`0x01`, `0x02`)
- Check if driver is in control mode (see serial output)
- Verify motor power supply is on and sufficient (24-48V)
- Check motor phase connections (U, V, W)

### Problem: ESP32 crashes or reboots
**Solutions:**
- Check power supply (ESP32 needs stable 5V)
- Verify ground connections (common ground for all devices)
- Add decoupling capacitors near ESP32 power pins
- Check for electrical noise (use shielded CAN cable)

### Problem: Packet loss or high latency
**Solutions:**
- Check WiFi signal strength (ESP-NOW range ~100m)
- Verify computer MAC address in ESP32 code
- Reduce CAN/ESP-NOW send rates if needed
- Check for WiFi interference (change channel)

---

## Safety Warnings

⚠️ **HIGH VOLTAGE:** Motor drivers use 24-48V DC. Risk of electric shock.

⚠️ **MOVING PARTS:** Motors can generate high torque. Secure all mechanical components.

⚠️ **CURRENT DRAW:** Motors can draw 10+ amps. Use appropriate power supply and wiring.

⚠️ **EMERGENCY STOP:** Always have an accessible emergency stop mechanism.

⚠️ **TESTING:** Start with low torque values (0.1-1 Nm) before increasing.

---

## Next Steps

After hardware setup:
1. Calibrate motor zero positions
2. Tune control parameters (Kp, Kd) for your mechanical setup
3. Test bilateral teleoperation with both motors
4. Collect performance data using `research_data_logger.py`
5. Compare centralized (Python) vs. decentralized (ESP32-ESP32) control

---

## References

- **MIT Cheetah Motor Driver:** https://github.com/bgkatz/3phase
- **ESP32 TWAI (CAN) Driver:** https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/peripherals/twai.html
- **Steadywin GM8018:** Check manufacturer datasheet for detailed specifications
- **CAN Bus Basics:** https://www.ti.com/lit/an/sloa101b/sloa101b.pdf

---

**Document Version:** 1.0  
**Last Updated:** 2024
