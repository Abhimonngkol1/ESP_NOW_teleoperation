# Adaptive Unilateral Control Guide

## Overview

The **Adaptive Unilateral Teleoperation** program (`unilateral_teleop_adaptive.c`) automatically detects the ESP32 packet transmission rate and adapts the control loop frequency to match it. This is designed for benchmarking raw packet WiFi communication with ESP-NOW.

## Architecture

```
ESP32 Motor Node → ESP-NOW Packets → WiFi Monitor Mode → PC Control → ESP-NOW → ESP32
```

- **ESP32**: Runs `motor_rawpacket_benchmark.cpp` firmware (sends motor state at variable rates)
- **PC**: Runs `unilateral_teleop_adaptive` (receives packets, runs PD+Kalman control, sends commands back)
- **WiFi**: PC uses WiFi dongle in **monitor mode** to receive/send raw 802.11 packets

## Key Features

✅ **Auto-detection**: Detects ESP32 transmission rate (250-1500 Hz)  
✅ **Adaptive control**: Matches control loop frequency to ESP32 rate  
✅ **PD + Kalman**: Simple PD control with Kalman filtering for smooth estimation  
✅ **Unilateral control**: Motor 1 follows position = 0 (can be extended to bilateral)  
✅ **Minimal output**: Only essential stats every 5 seconds  
✅ **No unnecessary processing**: Optimized for fair benchmarking  

## Hardware Requirements

### ESP32 Setup
- ESP32 board with motor encoder (Motor ID = 1)
- Flash with `motor_rawpacket_benchmark.cpp` firmware
- MAC address configured in C program (default: `A8:42:E3:CA:2D:E4`)

### PC Setup
- Linux machine (tested on Ubuntu/Debian)
- WiFi dongle supporting **monitor mode** (e.g., Ralink RT5370, Atheros AR9271)
- Root access (required for raw packet sockets)

## Setup Instructions

### 1. Configure ESP32 Firmware

Flash the ESP32 with the raw packet benchmark firmware:

```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -e esp32dev -t upload
```

**Important**: Verify the Motor ID is set to 1 in `motor_rawpacket_benchmark.cpp`:
```cpp
#define MOTOR_ID 1  // Change to 2 for the second ESP32
```

### 2. Set Up WiFi Monitor Mode

Find your WiFi interface:
```bash
iwconfig
```

Put interface in monitor mode:
```bash
sudo ifconfig wlxe84e06b03eaa down
sudo iwconfig wlxe84e06b03eaa mode monitor
sudo ifconfig wlxe84e06b03eaa up
```

Set WiFi channel to 1 (must match ESP32):
```bash
sudo iwconfig wlxe84e06b03eaa channel 1
```

Verify monitor mode is enabled:
```bash
iwconfig wlxe84e06b03eaa
```

Expected output:
```
wlxe84e06b03eaa  IEEE 802.11  Mode:Monitor  Frequency:2.412 GHz
```

### 3. Configure MAC Addresses

Edit `unilateral_teleop_adaptive.c` and set the correct Motor 1 MAC address:

```c
// Motor MAC address (line ~65)
static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};
```

To find your ESP32's MAC address, upload the firmware and check the Serial Monitor:
```
MAC Address: A8:42:E3:CA:2D:E4
```

### 4. Compile the Program

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
gcc -o unilateral_teleop_adaptive unilateral_teleop_adaptive.c -O3 -Wall -lm -lpthread
```

## Running the Benchmark

### 1. Start ESP32 Firmware

Connect ESP32 via USB and open serial monitor:
```bash
pio device monitor -e esp32dev
```

Press `s` to start the benchmark. The ESP32 will cycle through test frequencies:
- 250 Hz (30 seconds)
- 500 Hz (30 seconds)
- 750 Hz (30 seconds)
- 1000 Hz (30 seconds)
- 1250 Hz (30 seconds)
- 1500 Hz (30 seconds)

### 2. Start PC Control Program

In a separate terminal:
```bash
sudo ./unilateral_teleop_adaptive wlxe84e06b03eaa
```

Replace `wlxe84e06b03eaa` with your WiFi interface name.

### 3. Monitor Output

The program will automatically detect the ESP32's transmission rate and adapt:

```
==============================================================
Adaptive Unilateral Teleoperation Control
==============================================================
Interface: wlxe84e06b03eaa
Control: PD + Kalman filtering
Auto-detecting ESP32 packet rate...
==============================================================

[Rate Detected] 250 Hz
[5s] Rate=250Hz | RX=1250 Loss=0.2% | Pos=0.012 Vel=0.003 Torque=0.095

[Rate Detected] 500 Hz
[35s] Rate=500Hz | RX=17500 Loss=0.1% | Pos=0.008 Vel=0.002 Torque=0.064
```

**Stats explanation**:
- `Rate`: Current control loop frequency (auto-detected)
- `RX`: Total packets received from ESP32
- `Loss`: Packet loss rate (%)
- `Pos/Vel/Torque`: Current motor state

### 4. Stop the Test

Press `Ctrl+C` to gracefully shutdown both ESP32 and PC programs.

## ESP32 Test Frequencies

The ESP32 firmware cycles through these frequencies (30 seconds each):

| Frequency | Expected Interval | Use Case |
|-----------|------------------|----------|
| 250 Hz    | 4000 μs          | Baseline |
| 500 Hz    | 2000 μs          | Standard control |
| 750 Hz    | 1333 μs          | High-rate control |
| 1000 Hz   | 1000 μs          | Very high rate |
| 1250 Hz   | 800 μs           | Near-limit |
| 1500 Hz   | 667 μs           | Maximum rate |

The PC program will automatically detect and adapt to each frequency.

## Rate Detection Algorithm

The program uses a moving average to detect the ESP32 transmission rate:

1. **Measure intervals**: Tracks time between received packets
2. **Average over samples**: Uses 100 samples for stable estimate
3. **Update every 5 seconds**: Prints rate when detected or changed
4. **Adapt control loop**: Adjusts control thread timing to match ESP32 rate

**Configuration** (in `unilateral_teleop_adaptive.c`):
```c
#define MIN_CONTROL_HZ 250           // Minimum supported rate
#define MAX_CONTROL_HZ 1500          // Maximum supported rate
#define RATE_DETECTION_SAMPLES 100   // Samples for averaging
#define RATE_UPDATE_INTERVAL 5.0     // Update rate every 5s
```

## Control Algorithm

### PD Control
```
error_pos = target_pos - current_pos
error_vel = target_vel - current_vel
torque = KP * error_pos + KD * error_vel - DAMPING * current_vel
```

**Parameters**:
- `KP = 8.0`: Position gain
- `KD = 0.5`: Velocity gain
- `DAMPING = 0.1`: Damping coefficient
- `TORQUE_CLAMP = 2.0`: Maximum torque (N⋅m)

### Kalman Filter
- **State**: `[position, velocity]`
- **Process noise**: 0.01
- **Measurement noise**: 0.1
- **Prediction**: Linear motion model
- **Update**: Fuses encoder measurements

## Packet Format

### Motor State (ESP32 → PC, 24 bytes)
```c
struct MotorState {
    uint8_t motor_id;        // Motor ID (1 or 2)
    uint8_t padding;
    uint16_t seq_num;        // Sequence number
    uint8_t padding2[4];
    uint32_t timestamp_us;   // Timestamp (μs)
    float position;          // Position (rad)
    float velocity;          // Velocity (rad/s)
    float torque;            // Torque (N⋅m)
};
```

### Motor Command (PC → ESP32, 24 bytes)
```c
struct MotorCommand {
    uint8_t motor_id;        // Motor ID
    uint8_t padding1;
    uint8_t padding2;
    uint8_t padding3;
    float position;          // Target position (rad)
    float velocity;          // Target velocity (rad/s)
    float torque;            // Commanded torque (N⋅m)
    float timestamp;         // PC timestamp (μs)
    float reserved;
};
```

## Troubleshooting

### WiFi Interface Not Found
```bash
# List all network interfaces
ip link show

# Check wireless interfaces specifically
iwconfig
```

### Monitor Mode Not Working
```bash
# Bring interface down first
sudo ifconfig <interface> down

# Set monitor mode
sudo iwconfig <interface> mode monitor

# Bring interface up
sudo ifconfig <interface> up

# Verify
iwconfig <interface>
```

### No Packets Received
1. **Check WiFi channel**: Must be channel 1
   ```bash
   sudo iwconfig <interface> channel 1
   ```

2. **Check ESP32 MAC**: Verify MAC address matches in code
   - ESP32 Serial Monitor shows: `MAC Address: A8:42:E3:CA:2D:E4`
   - Update `MOTOR1_MAC` in C code if different

3. **Check ESP32 running**: ESP32 should show "Sent: X | RX: Y" messages

4. **Check monitor mode**: Should show "Mode:Monitor" in `iwconfig`

### High Packet Loss
- **WiFi interference**: Move away from 2.4 GHz sources
- **Distance**: Keep ESP32 within 1-2 meters of PC
- **CPU load**: Close other programs (especially web browsers)
- **USB issues**: Try different USB port for WiFi dongle

### Rate Not Detected
- **Insufficient packets**: Wait at least 5-10 seconds for detection
- **Rate too high/low**: Check `MIN_CONTROL_HZ` and `MAX_CONTROL_HZ` limits
- **Packet loss**: High loss prevents accurate rate estimation

## Comparison to Bilateral Control

| Feature | Bilateral (full) | Unilateral (adaptive) |
|---------|------------------|------------------------|
| Motors | 2 (follow each other) | 1 (follows zero position) |
| Control | Coupled PD | Independent PD |
| Complexity | High | Low |
| CPU load | Higher | Lower |
| Benchmarking | Full system | Communication only |

## Advanced: Extending to Bilateral

To convert this to bilateral control (Motor 1 follows Motor 2):

1. Add Motor 2 data structures and MAC address
2. Process Motor 2 packets in RX thread
3. Modify control thread:
   ```c
   // Motor 1 follows Motor 2
   double target_pos = motor2_data.kf.x[0];
   double target_vel = motor2_data.kf.x[1];
   
   // Motor 2 follows Motor 1
   // ... (similar logic)
   ```

See `bilateral_teleop_full_cv1.c` for full bilateral implementation.

## Performance Tips

1. **CPU Affinity**: Pin threads to specific cores
2. **Real-time Priority**: Use `chrt` for RT scheduling
3. **Disable Power Saving**: Turn off WiFi power management
4. **Close Background Apps**: Minimize CPU load
5. **Use Fast USB**: USB 3.0 port for WiFi dongle

## Code Organization

```
unilateral_teleop_adaptive.c
├── Configuration (lines 1-75)
│   ├── Control parameters (KP, KD, DAMPING)
│   ├── Kalman parameters
│   └── MAC addresses
├── Data Structures (lines 76-130)
│   ├── MotorState (from ESP32)
│   ├── MotorCommand (to ESP32)
│   └── MotorData (local state)
├── Kalman Filter (lines 160-270)
│   ├── kalman_init()
│   ├── kalman_predict()
│   └── kalman_update()
├── Socket Setup (lines 270-360)
│   ├── create_raw_socket()
│   └── send_espnow_packet()
├── RX Thread (lines 440-490)
│   ├── Packet reception
│   ├── ESP-NOW parsing
│   └── Rate detection
├── Control Thread (lines 500-600)
│   ├── Kalman prediction
│   ├── PD control
│   └── Command transmission
└── Main (lines 610-649)
    ├── Socket creation
    ├── Thread spawning
    └── Cleanup
```

## Related Files

- **ESP32 Firmware**: `esp_firmware/src/motor_rawpacket_benchmark.cpp`
- **Bilateral Control**: `computer_monitor/c_implementation/bilateral_teleop_full_cv1.c`
- **Gateway (Serial)**: `computer_monitor/c_implementation/bilateral_teleop_gateway_minimal.c`
- **WiFi Setup**: `setup_wifi_dongle.sh`

## References

- [COMMAND_CHEAT_SHEET.md](COMMAND_CHEAT_SHEET.md) - Quick reference for all commands
- [HARDWARE_SETUP_GUIDE.md](HARDWARE_SETUP_GUIDE.md) - Hardware wiring and setup
- [HOW_IT_WORKS.md](../architecture/HOW_IT_WORKS.md) - System architecture explanation
- [BENCHMARK_INSTRUCTIONS.md](BENCHMARK_INSTRUCTIONS.md) - General benchmarking guide
