# ESP32 Motor Simulator - User Guide

## Overview
This simulator creates virtual motors for bilateral teleoperation testing without requiring physical motors. Each ESP32 simulates motor dynamics, tracks state (position, velocity, torque), and communicates with a computer via ESP-NOW.

## Hardware Requirements
- 2x ESP32 development boards
- 2x USB cables (data-capable)
- Computer with WiFi adapter

## Setup Instructions

### 1. Get Your Computer's MAC Address

**On Windows:**
```powershell
ipconfig /all
```
Look for your WiFi adapter's "Physical Address" (format: `XX-XX-XX-XX-XX-XX`)

**On Linux:**
```bash
ifconfig
# or
ip link show
```

### 2. Update MAC Address in Code

Open both `simulator_motor.cpp` and `simulator_motor2.cpp` and update line 15:

```cpp
// Replace with YOUR computer's MAC address
uint8_t computerAddress[] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};
```

Convert your MAC address format:
- `1C-BF-CE-58-2E-B1` → `{0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1}`

### 3. Flash Motor 1

1. Connect first ESP32 to USB port (should appear as COM3 or similar)
2. Update `platformio.ini`:
   ```ini
   upload_port = COM3
   build_src_filter = 
       -<*>
       +<simulator_motor.cpp>
   ```
3. Build and upload:
   - Press `Ctrl+Alt+B` to build
   - Press `Ctrl+Alt+U` to upload
4. Note the ESP32's MAC address from startup message

### 4. Flash Motor 2

1. Swap ESP32s (or use second USB port)
2. Update `platformio.ini`:
   ```ini
   upload_port = COM3  # Or COM4 if using second port
   build_src_filter = 
       -<*>
       +<simulator_motor2.cpp>
   ```
3. Build and upload again
4. Note this ESP32's MAC address

### 5. Monitor Both Motors

**Option A: Use VS Code Tasks**
1. Press `Ctrl+Shift+P`
2. Type "Tasks: Run Task"
3. Select "Monitor Both Motors"
4. Both serial monitors will open side-by-side

**Option B: Manual Terminal Commands**
```powershell
# Terminal 1 - Motor 1
C:\Users\<your_user>\.platformio\penv\Scripts\platformio.exe device monitor -p COM3

# Terminal 2 - Motor 2
C:\Users\<your_user>\.platformio\penv\Scripts\platformio.exe device monitor -p COM4
```

## Serial Monitor Commands

While monitoring, you can send these commands:

- **`w`** - Apply positive torque (0.5 N⋅m)
- **`s`** - Apply negative torque (-0.5 N⋅m)
- **`x`** - Stop motor (zero torque)
- **`r`** - Reset position and velocity to zero
- **`m`** - Print detailed metrics (packets sent/received, delays, current state)
- **`i`** - Print ESP32 MAC address

## Configuration Options

You can adjust these parameters in the code (lines 11-13):

```cpp
#define MOTOR_ID 1              // Motor identifier (1 or 2)
#define SIMULATE_DELAY_MS 0     // Network delay in milliseconds (0 = no delay)
#define PACKET_LOSS_PERCENT 0   // Simulate packet loss (0-100%)
```

### Testing Network Issues

To simulate network problems:
```cpp
#define SIMULATE_DELAY_MS 50    // Add 50ms network delay
#define PACKET_LOSS_PERCENT 5   // Drop 5% of packets
```

## Virtual Motor Parameters

The simulator uses realistic motor dynamics:

```cpp
const float INERTIA = 0.01f;   // kg⋅m² (rotational inertia)
const float DAMPING = 0.05f;   // Damping coefficient
const float FRICTION = 0.02f;  // Friction torque
```

These can be adjusted in lines 36-38 of the code to match your target motor characteristics.

## Understanding the Output

### Startup Messages
```
=== Motor Simulator 1 Starting ===
MAC Address: XX:XX:XX:XX:XX:XX
Simulator ready!
Commands: w=forward, s=backward, x=stop, r=reset, m=metrics
```

### Running State (every 1 second)
```
M1 State - Pos: 0.123, Vel: 0.456, Torque: 0.500
```
- **Pos**: Position in radians (-2π to 2π)
- **Vel**: Angular velocity in rad/s
- **Torque**: Applied torque in N⋅m

### Received Commands
```
Received command - Torque: 0.500, Target Pos: 1.234
```

### Metrics Output (press 'm')
```
=== METRICS ===
Motor ID: 1
Packets Sent: 1234
Packets Received: 567
Estimated Packet Loss: 5 (0.4%)
Average Delay: 125 us
Current State - Pos: 0.123 rad, Vel: 0.456 rad/s, Torque: 0.500 Nm
===============
```

## Troubleshooting

### ESP32 Won't Upload
- **Solution**: Press and hold BOOT button while uploading
- **Alternative**: Try a different USB cable (must support data transfer)
- **Check**: Verify correct COM port in `platformio.ini`

### "No serial data received" Error
- Press BOOT button during upload
- Check USB cable quality
- Try different USB port
- Verify COM port is correct

### Can't See Both Monitors
- Make sure both ESP32s are plugged in
- Use split terminal or multiple terminal tabs
- Run the "Monitor Both Motors" task

### MAC Address Not Showing
- Unplug and replug USB cable to restart ESP32
- Press EN/RST button on ESP32
- Type `i` in serial monitor to print MAC address

### Wrong Motor ID Showing
- Verify you uploaded the correct file (`simulator_motor.cpp` vs `simulator_motor2.cpp`)
- Check `build_src_filter` in `platformio.ini`
- Rebuild and re-upload

### ESP32s Communicate with Computer
You need a computer-side program that:
1. Uses ESP-NOW to communicate
2. Sends `ComputerCommand` struct with torque commands
3. Receives `MotorState` struct with position/velocity/torque feedback

## Data Structures

### Sent from Computer to ESP32
```cpp
struct ComputerCommand {
    float position;   // Target position (rad)
    float velocity;   // Target velocity (rad/s)
    float torque;     // Commanded torque (N⋅m)
};
```

### Sent from ESP32 to Computer
```cpp
struct MotorState {
    uint8_t motor_id;  // 1 or 2
    float position;    // Current position (rad)
    float velocity;    // Current velocity (rad/s)
    float torque;      // Applied torque (N⋅m)
};
```

## Update Rate

- **Motor dynamics**: 100 Hz (10ms interval)
- **ESP-NOW transmission**: 100 Hz
- **Serial output**: 1 Hz (for readability)

## Next Steps

After setting up the simulators:
1. Record both ESP32 MAC addresses
2. Create computer-side program using these MAC addresses
3. Implement bilateral teleoperation control algorithm
4. Test communication and control loop

## File Structure

```
esp_firmware/
├── platformio.ini              # PlatformIO configuration
├── src/
│   ├── simulator_motor.cpp     # Motor 1 simulator
│   └── simulator_motor2.cpp    # Motor 2 simulator
└── .vscode/
    └── tasks.json              # VS Code tasks for monitoring
```

## Support

For issues or questions:
1. Check serial monitor output for error messages
2. Verify MAC addresses match
3. Test each ESP32 individually before running both
4. Use metrics command (`m`) to diagnose communication issues
