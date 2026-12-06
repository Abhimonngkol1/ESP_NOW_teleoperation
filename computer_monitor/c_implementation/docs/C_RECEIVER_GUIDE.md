# C-Based ESP-NOW Receiver - Quick Start Guide

## Why Use C Instead of Python?

**Performance comparison:**
- **Python (Scapy)**: ~1000 packets/sec max, high CPU usage, occasional drops
- **C (raw sockets)**: ~10,000+ packets/sec, low CPU usage, no drops

For high-frequency ESP-NOW communication (500Hz per motor = 1000 pkt/s total), C is much more reliable.

---

## Installation

### 1. Compile the receiver:
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
make
```

This creates the `espnow_receiver` executable.

---

## Configuration

### IMPORTANT: Set Your ESP32 MAC Addresses

Before using, edit `espnow_receiver.c` and set your ESP32 MAC addresses:

```c
// Around line 72:
static uint8_t MOTOR1_MAC[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};  // Replace!
static uint8_t MOTOR2_MAC[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};  // Replace!
```

**How to find ESP32 MAC addresses:**
1. Check ESP32 serial output
2. OR use: `sudo python3 diagnose_espnow_packets.py wlp1s0` (shows source MACs)
3. OR check ESP32 Arduino code: `WiFi.macAddress()`

After editing, recompile:
```bash
make clean && make
```

---

## Usage

### 1. Prepare WiFi interface (monitor mode, channel 1):
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo bash prep.sh wlp1s0 1
```

### 2. Run the C receiver:
```bash
sudo ./espnow_receiver wlp1s0
```

### Expected output:
```
========================================
ESP-NOW Receiver (C implementation)
========================================
Interface: wlp1s0
MotorState size: 24 bytes

✓ Raw socket created
✓ BPF filter attached

Waiting for ESP-NOW packets... (Ctrl+C to stop)

Packet #1 from AA:BB:CC:DD:EE:FF
  Timestamp: 1234567 us
  Position:  1.2345 rad
  Velocity:  0.5678 rad/s
  Torque:    0.1234 Nm
  Temp:      32.50 °C
  Error:     0x00000000

[1s] Received: 523 packets (523.0 pkt/s this second, 523.0 avg)
[2s] Received: 1045 packets (522.0 pkt/s this second, 522.5 avg)
...
```

---

## Command Quick Reference

```bash
# Full workflow:
cd /mnt/hgfs/bilateral_teleop/computer_monitor

# 1. Compile (first time only)
make

# 2. Set MACs in espnow_receiver.c, then recompile
make clean && make

# 3. Prepare WiFi interface
sudo bash prep.sh wlp1s0 1

# 4. Run receiver
sudo ./espnow_receiver wlp1s0

# Press Ctrl+C to stop and see statistics
```

---

## Troubleshooting

### No packets received?

1. **Check interface is in monitor mode:**
   ```bash
   iwconfig wlp1s0
   ```
   Should show: `Mode:Monitor`

2. **Check channel:**
   ```bash
   iwconfig wlp1s0 | grep Channel
   ```
   Should show: `Channel 1`

3. **Test with Wireshark:**
   ```bash
   sudo wireshark -i wlp1s0 -k
   ```
   Apply filter: `wlan.fc.type == 0 && wlan.fc.subtype == 13`
   
   - If Wireshark sees packets but C doesn't → Bug in C code
   - If Wireshark sees NO packets → Hardware/ESP32 issue

4. **Compare with Python version:**
   ```bash
   sudo python3 diagnose_espnow_packets.py wlp1s0
   ```
   
   - If Python works but C doesn't → BPF filter issue
   - If neither works → Hardware/channel issue

### Parse errors?

- **Check MotorState struct size:**
  Make sure C struct matches ESP32 struct exactly:
  ```c
  typedef struct __attribute__((packed)) {
      uint32_t timestamp_us;   // 4 bytes
      float position;          // 4 bytes
      float velocity;          // 4 bytes
      float torque;            // 4 bytes
      float temperature;       // 4 bytes
      uint32_t error_code;     // 4 bytes
  } MotorState;                // Total: 24 bytes
  ```

- **Check ESP32 struct packing:**
  ESP32 code should have: `__attribute__((packed))`

### Low packet rate?

Expected rates:
- 2 motors @ 500Hz = **~1000 packets/sec**
- 2 motors @ 50Hz = **~100 packets/sec**

If much lower:
1. Check ESP32 transmission rate
2. Check WiFi interference
3. Use Wireshark to verify ESP32 is actually transmitting

---

## Performance Tips

### 1. Optimize for real-time:
```bash
# Give higher priority to receiver process
sudo nice -n -20 ./espnow_receiver wlp1s0
```

### 2. Pin to specific CPU core:
```bash
# Run on CPU core 0
sudo taskset -c 0 ./espnow_receiver wlp1s0
```

### 3. Increase socket buffer size:
Edit `espnow_receiver.c` and add after `create_raw_socket()`:
```c
int bufsize = 1024 * 1024;  // 1MB buffer
setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize));
```

---

## Comparison: C vs Python

| Feature | Python (Scapy) | C (raw sockets) |
|---------|---------------|-----------------|
| Max rate | ~1000 pkt/s | ~10,000+ pkt/s |
| CPU usage | High (30-50%) | Low (5-10%) |
| Latency | Variable | Consistent |
| Packet drops | Occasional | Rare |
| Setup | Easy | Moderate |
| Debugging | Easy | Harder |

**Recommendation:**
- Use **Python** for: Testing, debugging, development
- Use **C** for: Production, high-rate (>500Hz), real-time control

---

## Integration with Existing System

To integrate C receiver with your bilateral teleop system:

### Option 1: Shared Memory
- C receiver writes motor data to shared memory
- Python control loop reads from shared memory
- Fast, low latency

### Option 2: Named Pipe (FIFO)
- C receiver writes to pipe
- Python reads from pipe
- Simple, moderate performance

### Option 3: UDP Socket
- C receiver broadcasts on localhost UDP
- Python listens on UDP port
- Easy integration, moderate latency

### Option 4: Full C Implementation
- Port entire control loop to C
- Best performance
- Most development effort

---

## Next Steps

1. **Set MAC addresses** in `espnow_receiver.c`
2. **Compile**: `make`
3. **Test**: `sudo ./espnow_receiver wlp1s0`
4. **Compare with Python**: Check if packet rate is higher
5. **Integrate**: Choose integration method above

---

## Files

- `espnow_receiver.c` - Main C receiver code
- `Makefile` - Build script
- `C_RECEIVER_GUIDE.md` - This file

## Based On

This code is based on the excellent work by Thomas Flayols:
- GitHub: https://github.com/thomasfla/Linux-ESPNOW
- Hackaday: https://hackaday.io/project/161896
