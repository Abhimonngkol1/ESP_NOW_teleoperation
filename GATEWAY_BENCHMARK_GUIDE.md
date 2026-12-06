# Gateway Architecture Benchmark Guide

## Architecture 2: ESP32 ← Gateway ESP32 ← USB → PC

This tests the gateway architecture where:
- 2 Motor ESP32s communicate via ESP-NOW
- 1 Gateway ESP32 relays packets to/from PC via USB serial  
- PC runs control loop (bilateral_teleop_gateway.c)

## Key Difference from Direct ESP32-ESP32:
- **Latency**: Motor → Gateway (2ms) + Gateway → PC → Gateway (1ms USB) + Gateway → Motor (2ms) = ~5ms total
- **Packet loss**: Gateway acts as buffer, should reduce loss
- **Processing**: PC does control (more powerful than ESP32)

---

## Files Needed:

### ESP32 Firmware (3 devices):
1. **Motor 1**: `communication_benchmark.cpp` (MOTOR_ID = 1)
2. **Motor 2**: `communication_benchmark.cpp` (MOTOR_ID = 2)  
3. **Gateway**: `espnow_gateway.cpp` (no changes needed - already relays packets)

### PC Program:
4. **gateway_benchmark.c** - New benchmark program (runs control + measures performance)

---

## Good News!

✅ **The gateway ESP32 firmware (`espnow_gateway.cpp`) needs NO changes** - it already relays all packets!

✅ **The motor ESP32 firmware (`communication_benchmark.cpp`) needs NO changes** - same code as direct architecture!

✅ **The analysis script works** - same CSV output format!

---

## What's Different:

**Only the PC-side program changes:**
- Instead of ESP32s talking directly, they go through gateway
- PC program reads from serial port (not raw WiFi)
- PC computes control torques and sends back through gateway
- Measures round-trip time: Motor1 → Gateway → PC → compute → Gateway → Motor2

---

## Setup Steps:

### 1. Flash ESP32s (Same as Direct Architecture)

```bash
# Motor 1
# Edit communication_benchmark.cpp: #define MOTOR_ID 1
cd esp_firmware
pio run -t upload

# Motor 2  
# Edit communication_benchmark.cpp: #define MOTOR_ID 2
pio run -t upload

# Gateway
# Edit platformio.ini to set default_envs = gateway
pio run -t upload -e gateway
```

### 2. Compile PC Gateway Benchmark

```bash
cd computer_monitor/c_implementation
gcc -o gateway_benchmark gateway_benchmark.c -O3 -Wall -lm -lpthread
```

### 3. Run Benchmark

```bash
# Linux/Mac:
sudo ./gateway_benchmark /dev/ttyUSB0

# Windows (PowerShell):
# (Need to port to Windows serial API or use WSL)
```

### 4. Press 's' on Both Motors

Open serial monitors for both motor ESP32s and press 's' to start.

The PC program will:
- Receive motor states via gateway
- Compute control torques
- Send commands back via gateway
- Log performance metrics

### 5. Collect Results

Data is saved in same format as direct ESP32 benchmark:
- `motor1_gateway_results.txt`
- `motor2_gateway_results.txt`

### 6. Analyze

```bash
python analyze_communication_benchmark.py motor1_gateway_results.txt
python analyze_communication_benchmark.py motor2_gateway_results.txt
```

---

## Expected Results vs Direct ESP32-ESP32:

| Metric | Direct ESP32 | Gateway | Difference |
|--------|--------------|---------|------------|
| **Latency** | 2ms | 5-7ms | +3-5ms (USB + extra hops) |
| **Jitter** | 200µs | 800-1200µs | +600-1000µs (USB buffering) |
| **Packet Loss** | 10% | 5-8% | Better (gateway buffers) |
| **Position Error** | 0.20 rad | 0.28-0.35 rad | Worse (higher latency) |

**Key Finding**: Gateway has lower packet loss but higher latency!

---

## Implementation Status:

✅ Motor firmware ready (use existing `communication_benchmark.cpp`)
✅ Gateway firmware ready (use existing `espnow_gateway.cpp`)  
⏳ Need to create: `gateway_benchmark.c` (PC-side benchmark program)

The PC program will be based on `bilateral_teleop_gateway.c` but add:
- Benchmark timing measurements
- Packet loss tracking  
- Arrival interval/jitter calculation
- CSV output matching the direct ESP32 format
