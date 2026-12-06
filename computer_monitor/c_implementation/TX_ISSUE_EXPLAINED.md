# ❌ ISSUE: bilateral_teleop_full_c Not Sending Commands to ESP32

## Problem Identified

The `bilateral_teleop_full_c` program is **NOT** successfully sending command packets to the ESP32 because:

### Root Cause
The `send_motor_command()` function is trying to send **Ethernet frames** on a **WiFi monitor mode** interface, which doesn't work. Monitor mode requires proper **802.11 frames with radiotap headers**.

### What's Wrong

```c
// Current code (BROKEN):
int send_motor_command(int sockfd, char *dev, uint8_t *dst_mac, MotorCommand *cmd) {
    // ...
    // Builds Ethernet frame (dst_mac, src_mac, ethertype)
    memcpy(packet, dst_mac, 6);
    memcpy(packet + 6, src_mac, 6);
    packet[12] = 0x88;  // Ethertype
    packet[13] = 0xF0;
    // ...
}
```

**Why this fails:**
1. ❌ WiFi in monitor mode cannot send Ethernet frames
2. ❌ ESP32 ESP-NOW expects 802.11 Action Frames, not Ethernet
3. ❌ Missing radiotap header required for injection
4. ❌ Missing proper 802.11 MAC header
5. ❌ Missing ESP-NOW vendor-specific information element

---

## What Should Happen

To send ESP-NOW packets from Linux, you need:

1. **Radiotap Header** (injection control)
2. **802.11 MAC Header** (frame control, addresses, sequence control)
3. **Action Frame Body**:
   - Category: Vendor Specific (127)
   - OUI: 0x18FE34 (Espressif)
   - Type: 4 (ESP-NOW)
   - MotorCommand payload

### Proper Packet Structure
```
┌─────────────────────────────────────────────────────────────┐
│ Radiotap Header (variable length, ~20-30 bytes)             │
├─────────────────────────────────────────────────────────────┤
│ 802.11 MAC Header (~24 bytes)                               │
│  - Frame Control (type=0, subtype=0xd action frame)         │
│  - Duration/ID                                              │
│  - Address 1 (destination MAC)                              │
│  - Address 2 (source MAC)                                   │
│  - Address 3 (BSSID - usually broadcast)                    │
│  - Sequence Control                                         │
├─────────────────────────────────────────────────────────────┤
│ Action Frame Body                                           │
│  - Category (0x7F vendor specific)                          │
│  - OUI (0x18, 0xFE, 0x34)                                   │
│  - Element ID (0xDD)                                        │
│  - Length                                                   │
│  - OUI Type (0x04 for ESP-NOW)                              │
│  - Payload (MotorCommand struct)                            │
└─────────────────────────────────────────────────────────────┘
```

---

## Why This Is Hard

1. **Complex Headers**: 802.11 frames have intricate header structures
2. **Radiotap Complexity**: Injection parameters (rate, power, channel, etc.)
3. **WiFi Driver Support**: Not all drivers support packet injection properly
4. **ESP-NOW Protocol**: Espressif's proprietary encapsulation
5. **Broadcast vs Unicast**: ESP-NOW uses special addressing

---

## Current System Behavior

### What bilateral_teleop_full_c Does:
✅ Receives packets from ESP32 (works fine)
✅ Processes motor states with Kalman filtering
✅ Calculates control torques
✅ Calls `send_motor_command()`
❌ **But commands never reach ESP32!**

### ESP32 Side:
- ESP32 is transmitting its state (position, velocity, torque)
- ESP32 is NOT receiving commands from Linux
- ESP32 continues in its default control mode

---

## Solutions

### Option 1: Use Serial/UART Communication (RECOMMENDED) ✅

**Best solution for bilateral control!**

```
Linux PC ←─────WiFi ESP-NOW─────→ ESP32 (Motor State)
         ←─────USB Serial────────→ ESP32 (Motor Commands)
```

**Advantages:**
- ✅ Reliable, low-latency
- ✅ No complex 802.11 injection needed
- ✅ Works with any WiFi dongle
- ✅ Deterministic timing
- ✅ Easy to implement

**Implementation:**
1. Keep WiFi for receiving motor states (current code works)
2. Add serial port for sending commands
3. ESP32 firmware already has serial command parser (probably)
4. Modify `send_motor_command()` to write to serial port

---

### Option 2: Scapy Python Script for Sending (Temporary) ⚙️

Use Python/Scapy for sending (it has 802.11 support):

```python
from scapy.all import *

def send_espnow_command(motor_id, kp, kd, torque):
    # Build proper 802.11 + ESP-NOW packet
    radiotap = RadioTap()
    dot11 = Dot11(
        type=0, subtype=13,  # Action frame
        addr1=motor_mac,
        addr2=source_mac,
        addr3="ff:ff:ff:ff:ff:ff"
    )
    # ... add ESP-NOW vendor specific action frame ...
    pkt = radiotap / dot11 / payload
    sendp(pkt, iface="wlp1s0", verbose=0)
```

**Advantages:**
- ✅ Scapy handles 802.11 complexity
- ✅ Can be called from C via system()

**Disadvantages:**
- ❌ Slower (system call overhead)
- ❌ Still complex to get right
- ❌ May not work with all WiFi dongles

---

### Option 3: Fix C Implementation with Proper 802.11 ⚠️

Implement full 802.11 injection in C:

**Advantages:**
- ✅ Fast
- ✅ Self-contained

**Disadvantages:**
- ❌ Very complex (100+ lines of code)
- ❌ Driver-dependent
- ❌ Requires deep 802.11 knowledge
- ❌ Debugging is painful

---

### Option 4: Receive-Only Mode (Current Workaround) 📊

**Just monitor, don't control:**

- Use bilateral_teleop_full_c for data collection
- ESP32 motors run in their own local control mode
- Analyze communication performance, packet loss, latency
- Good for research/analysis phase

**This is what's currently working!**

---

## Recommended Action Plan

### Phase 1: Data Collection (Current) ✅
```bash
# Use existing code for monitoring
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_c wlp1s0

# Collects data:
# - Motor states from both motors
# - Packet loss statistics
# - Latency measurements
# - CSV logs for analysis
```

### Phase 2: Add Serial Control (Next Step) 🎯
```
1. Connect ESP32 via USB
2. Modify bilateral_teleop_full_c to open serial port
3. Replace send_motor_command() with serial write
4. Test with one motor first
5. Add second motor
```

### Phase 3: Full Bilateral Teleoperation 🚀
```
- Receive motor states via WiFi (fast, works now)
- Send commands via Serial (reliable, easy to add)
- Achieve true bilateral control
- Collect research data
```

---

## Code Changes Needed for Serial Solution

### 1. Add Serial Port Support

```c
#include <termios.h>
#include <fcntl.h>

int serial_fd = -1;

int open_serial_port(const char *port) {
    serial_fd = open(port, O_RDWR | O_NOCTTY | O_SYNC);
    if (serial_fd < 0) {
        perror("Error opening serial port");
        return -1;
    }
    
    struct termios tty;
    memset(&tty, 0, sizeof tty);
    
    if (tcgetattr(serial_fd, &tty) != 0) {
        perror("Error from tcgetattr");
        return -1;
    }
    
    cfsetospeed(&tty, B115200);
    cfsetispeed(&tty, B115200);
    
    tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;
    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_cflag &= ~(PARENB | PARODD);
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CRTSCTS;
    
    tcsetattr(serial_fd, TCSANOW, &tty);
    
    return serial_fd;
}

int send_motor_command_serial(int motor_id, float kp, float kd, float torque) {
    if (serial_fd < 0) return -1;
    
    // Format: "M<id>,<kp>,<kd>,<torque>\n"
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "M%d,%.3f,%.3f,%.3f\n", 
             motor_id, kp, kd, torque);
    
    ssize_t written = write(serial_fd, cmd, strlen(cmd));
    return (written > 0) ? 0 : -1;
}
```

### 2. Update Main Code

```c
// In main():
serial_fd = open_serial_port("/dev/ttyUSB0");
if (serial_fd < 0) {
    fprintf(stderr, "Warning: Serial port not available, commands won't be sent\n");
}

// In control loop, replace:
// send_motor_command(sockfd, dev, MOTOR1_MAC, &cmd1);
// with:
send_motor_command_serial(MOTOR_ID_1, kp1, kd1, torque1);
send_motor_command_serial(MOTOR_ID_2, kp2, kd2, torque2);
```

---

## Summary

| Method | Complexity | Reliability | Performance | Status |
|--------|-----------|-------------|-------------|--------|
| **Current (WiFi TX)** | High | ❌ Broken | N/A | Not working |
| **Serial/UART** | Low | ✅ Excellent | ✅ Fast | **RECOMMENDED** |
| **Python/Scapy** | Medium | ⚠️ OK | ⚠️ Slower | Possible |
| **C 802.11** | Very High | ⚠️ Depends | ✅ Fast | Not worth it |
| **Monitor Only** | None | ✅ Perfect | ✅ Fast | **Current** |

---

## Next Steps

1. **Confirm ESP32 has serial command interface**
   - Check ESP32 firmware for serial protocol
   - Test with minicom/screen first

2. **Add serial support to bilateral_teleop_full_c**
   - ~50 lines of code
   - Much simpler than 802.11 injection

3. **Test with single motor**
   - Verify commands are received
   - Check control loop timing

4. **Scale to bilateral system**
   - Add second motor
   - Tune control parameters

---

## Files Affected

- `/mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/bilateral_teleop_full_c.c`
  - Current `send_motor_command()` function doesn't work
  - Need to replace with serial implementation

---

## Current Workaround

**For now, use bilateral_teleop_full_c as a monitoring/data collection tool:**

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_c wlp1s0
```

**What this does:**
- ✅ Receives motor states via WiFi
- ✅ Processes with Kalman filtering
- ✅ Calculates control torques (but doesn't send them)
- ✅ Logs all data to CSV
- ✅ Tracks packet loss and latency

**Use this for:**
- Communication performance analysis
- Packet loss characterization
- Latency measurements
- Algorithm development
- System identification

---

**Created:** December 9, 2025
**Status:** Issue identified, solution recommended
**Priority:** Medium (system works for monitoring, needs serial for control)
