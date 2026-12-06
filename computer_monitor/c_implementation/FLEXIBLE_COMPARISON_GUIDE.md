# 🔄 Flexible Architecture Comparison Guide

## Problem: Limited USB Ports

If you don't have enough USB ports to run both motor ESP32s and the gateway ESP32 simultaneously, use the **step-by-step comparison mode**.

---

## 🚀 Usage Options

### Option 1: Run Both Tests Sequentially (if you have enough USB ports)
```bash
sudo ./compare_architectures.sh wlp1s0 /dev/ttyUSB1
```

### Option 2: Run Tests Separately (recommended if limited USB ports)

#### Step 1: Run Raw Socket Test
```bash
# Setup: Connect both motor ESP32s via USB
sudo ./compare_architectures.sh rawsocket wlp1s0
```

#### Step 2: Change Hardware Setup
```
1. Disconnect motor ESP32s from USB
2. Flash gateway firmware to spare ESP32
3. Connect gateway ESP32 via USB
4. Power motor ESP32s externally (or leave unpowered for now)
```

#### Step 3: Run Gateway Test
```bash
# Find serial device: ls -la /dev/ttyUSB*
sudo ./compare_architectures.sh gateway /dev/ttyUSB1
```

#### Step 4: Compare Results
```bash
sudo ./compare_architectures.sh compare
```

---

## 📋 Complete Workflow Example

### Test 1: Raw Socket Architecture

```bash
# 1. Make sure motor ESP32s are connected via USB and powered
$ ls -la /dev/ttyUSB*
crw-rw---- 1 root dialout 188, 0 Dec 11 14:09 /dev/ttyUSB0  # Motor 1
crw-rw---- 1 root dialout 188, 1 Dec 11 14:09 /dev/ttyUSB1  # Motor 2

# 2. Check WiFi interface
$ iwconfig
wlp1s0    IEEE 802.11  ...

# 3. Run raw socket test
$ sudo ./compare_architectures.sh rawsocket wlp1s0

# Wait for test to complete (60 seconds)
# Results saved to /tmp/raw_socket_test.log

# 4. You'll see:
✅ Raw Socket Test Complete!
Raw Socket Results:
  Total packets:     15000
  Motor 1 loss:      1500 packets (10.00%)
  ...
```

### Test 2: Gateway Architecture

```bash
# 5. Disconnect motor ESP32s from USB
# (You can power them externally or leave them off for now)

# 6. Flash gateway firmware to spare ESP32
$ cd /mnt/hgfs/bilateral_teleop/esp_firmware
$ # Edit src to use espnow_gateway.cpp
$ pio run -t upload

# 7. Connect gateway ESP32 via USB
$ ls -la /dev/ttyUSB*
crw-rw---- 1 root dialout 188, 1 Dec 11 14:09 /dev/ttyUSB1  # Gateway

# 8. Power motor ESP32s (external power or reconnect USB)

# 9. Run gateway test
$ cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
$ sudo ./compare_architectures.sh gateway /dev/ttyUSB1

# Wait for test to complete (60 seconds)
# Results saved to /tmp/gateway_test.log

# 10. You'll see:
✅ Gateway Test Complete!
Gateway Results:
  Total packets:     15200
  Motor 1 loss:      200 packets (1.30%)
  ...
```

### Test 3: Compare Results

```bash
# 11. Generate comparison
$ sudo ./compare_architectures.sh compare

# You'll see:
======================================================================
COMPARISON SUMMARY
======================================================================

Metric                    | Raw Socket           | Gateway
------------------------------------------------------------------------
Total Packets             | 15000                | 15200
Motor 1 Loss Rate         | 10.00%               | 1.30%
Motor 2 Loss Rate         | 9.80%                | 1.25%
Parse Errors              | 0                    | 0
Avg RTT (ms)              | 5.23                 | 3.45
Position Error (rad)      | 0.0123               | 0.0098
Velocity Error (rad/s)    | 0.0045               | 0.0032
======================================================================

ANALYSIS:
✅ Gateway has 87.0% lower packet loss than raw socket!
   Recommendation: Use gateway architecture for production.
```

---

## 🔍 Troubleshooting

### Raw Socket Test Shows No Packets
```bash
# Check if WiFi is in monitor mode
$ iwconfig wlp1s0
# Should show: Mode:Monitor

# Check if motor ESP32s are transmitting
# Connect via serial monitor and verify packets are being sent
```

### Gateway Test Shows No Packets
```bash
# Check serial device exists
$ ls -la /dev/ttyUSB1

# Check gateway is receiving ESP-NOW packets
# Connect via serial monitor to gateway and verify packets are being received

# Check baud rate matches (921600)
```

### Compare Command Shows Missing Files
```bash
# Make sure you ran both tests first
$ ls -la /tmp/raw_socket_test.log /tmp/gateway_test.log

# If missing, re-run the tests
$ sudo ./compare_architectures.sh rawsocket wlp1s0
$ sudo ./compare_architectures.sh gateway /dev/ttyUSB1
$ sudo ./compare_architectures.sh compare
```

---

## 📝 Hardware Setups

### Setup 1: Raw Socket Test
```
┌─────────────┐       ┌─────────────┐
│  Motor ESP32│◄──USB─┤             │
│  (Motor 1)  │       │             │
└─────────────┘       │             │
                      │             │
┌─────────────┐       │   Computer  │
│  Motor ESP32│◄──USB─┤   (WiFi in  │
│  (Motor 2)  │       │   Monitor   │
└─────────────┘       │   Mode)     │
                      │             │
      │               │             │
      └──ESP-NOW──────►             │
                      └─────────────┘
```

### Setup 2: Gateway Test
```
┌─────────────┐                ┌─────────────┐
│  Motor ESP32│                │             │
│  (Motor 1)  │                │             │
│  (External  │                │             │
│   Power)    │                │             │
└─────────────┘                │             │
      │                        │             │
      └──ESP-NOW──┐            │             │
                  │            │             │
┌─────────────┐   │            │             │
│  Motor ESP32│   │      ┌─────────────┐     │
│  (Motor 2)  │   └─────►│  Gateway    │     │
│  (External  │          │  ESP32      │─USB─┤  Computer  │
│   Power)    │   ┌─────►│             │     │            │
└─────────────┘   │      └─────────────┘     │            │
      │           │                          │            │
      └──ESP-NOW──┘                          └────────────┘
```

---

## 🎯 Expected Results

**Hypothesis:** Gateway should have lower packet loss because it buffers ESP-NOW packets.

**Typical Results:**
- **Raw Socket:** 10-30% packet loss (collision at receiver)
- **Gateway:** 1-5% packet loss (gateway handles collision)
- **RTT:** Similar (both ~3-6ms)

---

## ✅ Success Checklist

### Before Testing:
- [ ] Both motor ESP32s have correct firmware flashed
- [ ] Motor ESP32s are configured with correct MAC addresses
- [ ] Gateway ESP32 has gateway firmware flashed
- [ ] Both architectures compiled successfully
- [ ] Know your WiFi interface name (`iwconfig`)
- [ ] Know your serial device name (`ls /dev/ttyUSB*`)

### During Testing:
- [ ] Raw socket test receives packets (RX > 0)
- [ ] Gateway test receives packets (RX > 0)
- [ ] Both tests run for full 60 seconds
- [ ] No crashes or errors

### After Testing:
- [ ] Both log files exist (`/tmp/raw_socket_test.log`, `/tmp/gateway_test.log`)
- [ ] Comparison shows packet loss rates
- [ ] Analysis makes recommendation
- [ ] Results are reproducible (run multiple times)

---

**Created:** December 11, 2025  
**Status:** ✅ Ready for step-by-step testing with limited USB ports!
