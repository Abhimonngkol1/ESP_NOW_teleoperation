# Unilateral Adaptive Control - Ready for Testing

## Summary

I've prepared the **Adaptive Unilateral Control** program that works with the ESP32 raw packet benchmark firmware. The program is compiled and ready to use.

## What It Does

✅ **Unilateral Control**: Motor 1 follows position = 0 (can be easily extended to bilateral)  
✅ **Adaptive Rate Detection**: Automatically detects ESP32 transmission rate (750/1000/1250/1500 Hz)  
✅ **PD + Kalman Control**: Full control algorithm with Kalman filtering  
✅ **Sends Torque + Position**: Commands torque and position back to ESP32  
✅ **Minimal Output**: Only essential stats, no unnecessary printing  

## Files

### C Program
**Location**: `/mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/unilateral_teleop_adaptive.c`  
**Binary**: `/mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/unilateral_teleop_adaptive`  
**Status**: ✅ Compiled and ready

### ESP32 Firmware
**Location**: `/mnt/hgfs/bilateral_teleop/esp_firmware/src/motor_rawpacket_benchmark.cpp`  
**Status**: Already exists, tested

**Test Frequencies**: 250, 500, 750, 1000, 1250, 1500 Hz (30 seconds each)

### Documentation
**Location**: `/mnt/hgfs/bilateral_teleop/ADAPTIVE_UNILATERAL_GUIDE.md`  
**Status**: ✅ Complete guide with setup, usage, and troubleshooting

## Quick Start

### 1. Flash ESP32
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -e esp32dev -t upload
pio device monitor -e esp32dev
# Press 's' to start benchmark
```

### 2. Setup WiFi Monitor Mode
```bash
sudo ifconfig wlxe84e06b03eaa down
sudo iwconfig wlxe84e06b03eaa mode monitor
sudo ifconfig wlxe84e06b03eaa up
sudo iwconfig wlxe84e06b03eaa channel 1
```

### 3. Run PC Program
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./unilateral_teleop_adaptive wlxe84e06b03eaa
```

Replace `wlxe84e06b03eaa` with your WiFi interface name.

## Expected Output

### ESP32 Serial Monitor
```
========================================
Raw Packet Benchmark - Motor Node
========================================
Motor ID: 1
MAC Address: A8:42:E3:CA:2D:E4
Test Frequencies: 250, 500, 750, 1000, 1250, 1500 Hz
Test Duration: 30 seconds per frequency
========================================
Press 's' to start benchmark

[TEST 1/6] Starting 250 Hz raw packet test...
[250 Hz] 1/30 sec | Sent: 250 | RX: 245
[250 Hz] 2/30 sec | Sent: 500 | RX: 492
...
```

### PC Program Output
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
[10s] Rate=250Hz | RX=2500 Loss=0.1% | Pos=0.008 Vel=0.002 Torque=0.064

[Rate Detected] 500 Hz
[35s] Rate=500Hz | RX=17500 Loss=0.1% | Pos=0.005 Vel=0.001 Torque=0.040
...
```

## How It Works

### Rate Detection
1. Measures time intervals between received packets
2. Averages over 100 samples
3. Updates detected rate every 5 seconds
4. Adapts control loop frequency to match ESP32 rate

### Control Loop
1. **Receive**: ESP32 sends motor state (position, velocity, torque)
2. **Kalman Predict**: Predicts state at current time
3. **Kalman Update**: Fuses measurement when packet arrives
4. **PD Control**: Computes torque to drive motor to position = 0
5. **Send Command**: Sends torque + position back to ESP32

### Packet Format

**Motor State (ESP32 → PC, 24 bytes)**:
```
motor_id (1) | padding (1) | seq_num (2) | padding (4) |
timestamp_us (4) | position (4) | velocity (4) | torque (4)
```

**Motor Command (PC → ESP32, 24 bytes)**:
```
motor_id (1) | padding (3) | position (4) | velocity (4) |
torque (4) | timestamp (4) | reserved (4)
```

## Control Parameters

```c
#define KP 8.0              // Position gain
#define KD 0.5              // Velocity gain  
#define DAMPING 0.1         // Damping coefficient
#define TORQUE_CLAMP 2.0    // Max torque (N⋅m)
```

## Kalman Filter

```c
#define PROCESS_NOISE 0.01       // Motion model uncertainty
#define MEASUREMENT_NOISE 0.1     // Encoder measurement noise
```

## Rate Detection Settings

```c
#define MIN_CONTROL_HZ 250           // Minimum rate
#define MAX_CONTROL_HZ 1500          // Maximum rate
#define RATE_DETECTION_SAMPLES 100   // Samples for averaging
#define RATE_UPDATE_INTERVAL 5.0     // Update every 5 seconds
```

## Extending to Bilateral

To convert to bilateral control (Motor 1 ↔ Motor 2):

1. **Add Motor 2 MAC address**:
   ```c
   static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};
   ```

2. **Add Motor 2 data structure**:
   ```c
   static MotorData motor2_data = {0};
   static pthread_mutex_t motor2_mutex = PTHREAD_MUTEX_INITIALIZER;
   ```

3. **Process Motor 2 packets** in RX thread

4. **Modify control thread**:
   ```c
   // Motor 1 follows Motor 2
   double target_pos = motor2_data.kf.x[0];
   double target_vel = motor2_data.kf.x[1];
   double error_pos = angle_diff(target_pos, pos1);
   
   // Motor 2 follows Motor 1
   double target_pos2 = pos1;
   double target_vel2 = vel1;
   double error_pos2 = angle_diff(target_pos2, pos2);
   ```

See `bilateral_teleop_full_cv1.c` for complete bilateral implementation.

## Differences from Bilateral Control

| Feature | Unilateral (adaptive) | Bilateral (full) |
|---------|----------------------|------------------|
| Motors | 1 | 2 |
| Target | Position = 0 | Follow each other |
| Complexity | Simple | Coupled control |
| CPU Load | Lower | Higher |
| Use Case | Communication benchmark | Full teleoperation |

## Troubleshooting

### No Packets Received
- ✅ Check WiFi interface is in monitor mode: `iwconfig`
- ✅ Check WiFi channel is 1: `sudo iwconfig wlxe84e06b03eaa channel 1`
- ✅ Check ESP32 MAC address matches in code
- ✅ Check ESP32 is running benchmark (press 's')

### Rate Not Detected
- ✅ Wait at least 10 seconds for initial detection
- ✅ Check packet loss is low (<1%)
- ✅ Verify ESP32 is sending packets (Serial Monitor shows "Sent: X")

### High Packet Loss
- ✅ Move ESP32 closer to PC (within 1-2 meters)
- ✅ Reduce WiFi interference (turn off other 2.4 GHz devices)
- ✅ Check USB connection for WiFi dongle
- ✅ Close other programs to reduce CPU load

## Performance Tips

1. **CPU Affinity**: Pin threads to specific cores
2. **Real-time Priority**: Run with `sudo chrt -f 99`
3. **Disable Power Saving**: Turn off WiFi power management
4. **Minimize Background Load**: Close browsers, etc.

## Next Steps

### For Unilateral Benchmarking
1. Flash ESP32 with `motor_rawpacket_benchmark.cpp`
2. Setup WiFi monitor mode
3. Run `unilateral_teleop_adaptive`
4. Let it cycle through all frequencies (6 × 30s = 3 minutes)
5. Analyze packet loss and latency

### For Bilateral Control
1. Use existing `bilateral_teleop_full_cv1.c` or `bilateral_teleop_gateway_minimal.c`
2. Flash both ESP32s with appropriate firmware
3. Run bilateral control program

## Files Summary

```
bilateral_teleop/
├── computer_monitor/
│   └── c_implementation/
│       ├── unilateral_teleop_adaptive.c      ✅ Source code
│       ├── unilateral_teleop_adaptive        ✅ Compiled binary
│       ├── bilateral_teleop_full_cv1.c       📚 Reference
│       └── bilateral_teleop_gateway_minimal.c 📚 Gateway version
├── esp_firmware/
│   └── src/
│       └── motor_rawpacket_benchmark.cpp     ✅ ESP32 firmware
└── ADAPTIVE_UNILATERAL_GUIDE.md              ✅ Complete guide
```

## Ready to Test! 🚀

Everything is compiled and ready. Just:
1. Flash the ESP32
2. Setup WiFi monitor mode  
3. Run the program
4. Watch it automatically adapt to ESP32 rates

Let me know if you need any adjustments or have questions!
