# Real Motor Integration: Shopping List & Quick Start

## Parts Shopping List

### 1. Motors & Drivers (Required)

#### Option A: Steadywin GM8018 with MIT Drivers
- **2x Steadywin GM8018 Motors** (~$200-400 each)
  - Brushless DC motor with encoder
  - 24V-48V operation
  - ~4-6 Nm rated torque
  - Where to buy: Alibaba, direct from Steadywin, or robotics suppliers

- **2x MIT Motor Drivers** (~$100-200 each)
  - Compatible with GM8018
  - CAN bus interface
  - Current control mode
  - Where to buy: MIT Biomimetics Lab store, or compatible alternatives

#### Option B: Alternative Motors (If GM8018 unavailable)
- **T-Motor AK80-9** or **AK70-10** (with built-in CAN driver)
- **ZLAC8015D** motors with CAN interface
- **RoboMaster M3508** motors with C620 ESC (CAN interface)

**Estimated Motor Cost: $400-1200 total**

---

### 2. ESP32 Hardware (Required)

- **2x ESP32 Development Boards** (~$10-15 each)
  - Recommended: ESP32-WROOM-32, ESP32-C3, or Seeed XIAO ESP32C3
  - Must support TWAI (CAN) peripheral
  - WiFi capable
  - Where to buy: Amazon, AliExpress, DigiKey, Mouser

- **2x MCP2551 or SN65HVD230 CAN Transceiver Modules** (~$3-5 each)
  - 3.3V to CAN differential signal conversion
  - Includes protection circuitry
  - Where to buy: Amazon, AliExpress, DigiKey

**Estimated ESP32/CAN Cost: $26-40 total**

---

### 3. Power Supply (Required)

- **24V-48V DC Power Supply** (~$30-80)
  - Minimum 10A capacity (for 2 motors)
  - Adjustable voltage preferred
  - Overcurrent protection
  - Where to buy: Amazon, Mean Well supplies

- **5V USB Power Supply** (~$5-10)
  - For ESP32 boards
  - 2A minimum per board

**Estimated Power Cost: $35-90 total**

---

### 4. Cables & Connectors (Required)

- **CAN Bus Cable** (~$10-20)
  - Twisted pair wire, 22-24 AWG
  - Shielded preferred
  - Length depends on your setup (2-5 meters)

- **2x 120Ω Resistors** (~$0.50)
  - 1/4 W rating
  - For CAN bus termination

- **Power Cables** (~$10-20)
  - 16-18 AWG for motor power
  - Appropriate connectors for your drivers

- **Jumper Wires / Breadboard** (~$5-10)
  - For ESP32 to CAN transceiver connections

**Estimated Cable Cost: $25-50 total**

---

### 5. Mechanical Setup (Optional but Recommended)

- **Motor Mounts** (~$20-50)
  - Bracket or frame to secure motors
  - Depends on your application

- **Coupling or Gears** (~$10-30)
  - To connect motors if needed for bilateral teleoperation
  - Or separate mechanisms for each motor

- **Enclosure/Case** (~$20-50)
  - To protect electronics
  - Ventilation for heat dissipation

**Estimated Mechanical Cost: $50-130 total**

---

### 6. Safety & Testing (Recommended)

- **Emergency Stop Button** (~$10-20)
  - Normally closed type
  - Interrupts motor power

- **Multimeter** (~$20-50)
  - For debugging and voltage checks

- **Oscilloscope** (~$50-300, optional)
  - For CAN bus signal debugging
  - Not required but helpful

**Estimated Safety/Testing Cost: $30-370 total**

---

## Total Cost Summary

| Category | Minimum | Recommended | Premium |
|----------|---------|-------------|---------|
| Motors & Drivers | $400 | $800 | $1200 |
| ESP32 & CAN | $26 | $35 | $40 |
| Power Supply | $35 | $60 | $90 |
| Cables & Connectors | $25 | $35 | $50 |
| Mechanical | $0 | $50 | $130 |
| Safety & Testing | $30 | $80 | $370 |
| **TOTAL** | **$516** | **$1060** | **$1880** |

---

## Where to Buy

### United States
- **Amazon** - Fast shipping, easy returns
- **DigiKey** / **Mouser** - Electronics components, high quality
- **RobotShop** - Specialty motors and robotics parts
- **AliExpress** - Budget option, slower shipping

### International
- **AliExpress** / **Alibaba** - Direct from China, bulk pricing
- **Banggood** - Electronics and motors
- **eBay** - Used/surplus parts

### Direct from Manufacturer
- **Steadywin** - Contact for GM8018 motors
- **MIT Biomimetics Lab** - For MIT drivers (if available)
- **T-Motor** - Alternative motors with built-in drivers

---

## Quick Start Guide (After Receiving Hardware)

### Step 1: Verify Parts
- [ ] Unbox and inspect all components
- [ ] Test power supplies with multimeter
- [ ] Check motor phase wires and connectors
- [ ] Verify ESP32 boards power on

### Step 2: Assemble CAN Bus System
1. **Connect CAN transceiver to ESP32:**
   - VCC → 3.3V
   - GND → GND
   - TX → GPIO 5 (or your chosen pin)
   - RX → GPIO 4 (or your chosen pin)

2. **Connect CAN transceiver to motor drivers:**
   - CANH → Driver CANH
   - CANL → Driver CANL
   - Add 120Ω resistor across CANH-CANL at **first** driver
   - Add 120Ω resistor across CANH-CANL at **last** driver

3. **Wire motor power:**
   - Connect 24V-48V supply to driver power inputs
   - **Common ground** for all devices
   - Connect motor phase wires (U, V, W) to driver outputs

### Step 3: Configure Motor Drivers
1. Power on motor drivers
2. Connect to driver via USB or CAN config tool
3. Set CAN IDs:
   - Motor 1: ID = 0x01
   - Motor 2: ID = 0x02
4. Set CAN baud rate to 500 kbps (if not default)
5. Save settings to driver EEPROM

### Step 4: Update ESP32 Firmware
1. Edit `platformio.ini`:
   ```ini
   build_src_filter = 
       -<*>
       +<steadywin_gm8018_controller.cpp>
   ```

2. Edit `steadywin_gm8018_controller.cpp`:
   - Set your computer MAC address
   - Adjust CAN_TX_PIN and CAN_RX_PIN if needed
   - Verify motor CAN IDs match your drivers

3. Compile and upload:
   ```bash
   cd esp_firmware
   platformio run --target upload --environment seeed_xiao_esp32c3
   ```

4. Monitor serial output:
   ```bash
   platformio device monitor
   ```
   Expected:
   ```
   ESP32 MAC Address: XX:XX:XX:XX:XX:XX
   CAN driver installed
   CAN driver started
   Entering motor control mode...
   Motor 1 entered control mode
   System ready!
   ```

### Step 5: Test Motor Communication
1. Keep serial monitor open
2. You should see motor position/velocity/torque updates
3. Manually rotate motor - values should change
4. If no data, check:
   - CAN wiring (CANH/CANL swapped?)
   - Termination resistors
   - Motor driver CAN ID
   - CAN baud rate (500 kbps)

### Step 6: Test with Python Control
1. Open Python control script:
   ```bash
   cd computer_monitor
   python monitor_with_metrics.py
   ```

2. Check for motor state messages
3. **Important:** Start with **low torque** commands (0.1 Nm)
4. Gradually increase torque if motor responds correctly

### Step 7: Safety Testing
- [ ] Emergency stop button interrupts motor power
- [ ] Motors stop when ESP32 disconnects
- [ ] No overheating after 1 minute of operation
- [ ] No unusual motor sounds or vibrations

---

## Pre-Purchase Questions Checklist

Before buying hardware, consider:

- [ ] **Budget:** Do I have $500-1500 available?
- [ ] **Space:** Do I have room for motor setup?
- [ ] **Tools:** Do I have soldering iron, crimpers, multimeter?
- [ ] **Time:** Can I dedicate 4-8 hours for assembly/testing?
- [ ] **Expertise:** Am I comfortable with electronics and CAN bus?
- [ ] **Safety:** Do I have a safe workspace for testing?
- [ ] **Research Goals:** Do I need real motors for my paper/thesis?

---

## Alternative: Start with Simulator

**If you answered "no" to several questions above:**

**Continue using the simulator!**

Advantages:
- ✅ Zero hardware cost
- ✅ Safe experimentation
- ✅ Faster algorithm development
- ✅ No setup time
- ✅ Same Python control code

You can always transition to real hardware later for final validation.

---

## Recommended Purchase Order

### Phase 1 (Test CAN Bus First)
1. Buy 1x ESP32 board
2. Buy 1x CAN transceiver
3. Buy jumper wires
4. Test CAN bus with existing hardware (if available)

### Phase 2 (Add One Motor)
1. Buy 1x motor + driver
2. Buy power supply
3. Test single motor control
4. Verify system works before buying second motor

### Phase 3 (Complete System)
1. Buy second motor + driver + ESP32
2. Implement bilateral teleoperation
3. Add safety features (E-stop, enclosure)

**This staged approach reduces risk and cost if issues arise.**

---

## Support Resources

### Documentation in This Repository
- `HARDWARE_SETUP_GUIDE.md` - Detailed wiring and setup
- `SIMULATOR_VS_REAL_MOTORS.md` - Code comparison
- `steadywin_gm8018_controller.cpp` - ESP32 firmware for real motors

### External Resources
- **ESP32 TWAI (CAN) Driver:** https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/peripherals/twai.html
- **MIT Cheetah Motor Controller:** https://github.com/bgkatz/3phase
- **CAN Bus Tutorial:** https://www.csselectronics.com/pages/can-bus-simple-intro-tutorial

### Community Help
- **ESP32 Forum:** https://esp32.com
- **PlatformIO Community:** https://community.platformio.org
- **Robotics Stack Exchange:** https://robotics.stackexchange.com

---

## Final Recommendation

1. **Continue with simulator** until control algorithms are stable
2. **Purchase Phase 1 hardware** (ESP32 + CAN transceiver) to test CAN basics
3. **If CAN works well**, proceed to Phase 2 (one motor)
4. **If one motor works**, complete system with Phase 3

This minimizes financial risk while ensuring each stage works before proceeding.

---

## Need Help Deciding?

**Questions to ask yourself:**

1. **Is my research deadline soon?**
   - If yes: Continue with simulator (faster)
   - If no: Consider real hardware (more impressive results)

2. **Do I need real-world data?**
   - If yes: Real hardware required
   - If no: Simulator sufficient

3. **Will I present/demo the system?**
   - If yes: Real hardware more impressive
   - If no: Simulator sufficient

4. **Do I have hardware support/expertise?**
   - If yes: Real hardware feasible
   - If no: Stick with simulator

**When in doubt, ask your advisor or colleagues for advice!**

---

**Good luck with your project! Feel free to ask questions during hardware setup.**
