# 🚀 Quick Test Guide - Architecture Comparison

## ⚡ 5-Minute Quick Test

### 1. Compile Both Programs
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Compile raw socket version
gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread

# Compile gateway version
gcc -o bilateral_teleop_gateway bilateral_teleop_gateway.c -O3 -Wall -lm -lpthread
```

### 2. Flash Gateway Firmware (if testing gateway)
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware

# Edit platformio.ini to use espnow_gateway.cpp
# Then flash to spare ESP32
pio run -t upload
```

### 3. Run Automated Comparison
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

# Run full comparison (60s each architecture)
sudo ./compare_architectures.sh wlp1s0 /dev/ttyUSB0
```

---

## 📊 What You'll See

### During Raw Socket Test:
```
[10] RX: 2500 (M1:1250 M2:1250) TX: 2500 Errors: 0 PosErr: 0.0123 rad VelErr: 0.0045 rad/s RTT: 5.23 ms
```

### During Gateway Test:
```
[10] RX: 2500 (M1:1250 M2:1250) TX: 2500+2500 Errors: 0 PosErr: 0.0098 rad VelErr: 0.0032 rad/s RTT: 3.45 ms
```

### Final Comparison Table:
```
Metric                    | Raw Socket           | Gateway
------------------------------------------------------------------------
Total Packets             | 15000                | 15000
Motor 1 Loss Rate         | 12.30%               | 2.50%
Motor 2 Loss Rate         | 11.80%               | 2.30%
Parse Errors              | 0                    | 0
Avg RTT (ms)              | 5.23                 | 3.45
Position Error (rad)      | 0.0123               | 0.0098
Velocity Error (rad/s)    | 0.0045               | 0.0032
========================================================================

ANALYSIS:
✅ Gateway has 79.7% lower packet loss than raw socket!
   Recommendation: Use gateway architecture for production.
```

---

## 🔍 Manual Testing (If Script Doesn't Work)

### Test Raw Socket Architecture:
```bash
# 1. Set WiFi to monitor mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1

# 2. Run program (Ctrl+C to stop after 60s)
sudo ./bilateral_teleop_full_c wlp1s0 | tee raw_socket_test.log

# 3. Reset WiFi to normal mode
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode managed
sudo ifconfig wlp1s0 up
```

### Test Gateway Architecture:
```bash
# 1. Connect gateway ESP32 via USB
# (should appear as /dev/ttyUSB0)

# 2. Run program (Ctrl+C to stop after 60s)
sudo ./bilateral_teleop_gateway /dev/ttyUSB0 | tee gateway_test.log
```

### Extract Metrics Manually:
```bash
# From raw_socket_test.log:
grep -oP '\[\d+\] RX: \K\d+' raw_socket_test.log | tail -1  # Total RX
grep "Lost:" raw_socket_test.log | grep -A 5 "Motor 1:" | tail -1  # M1 loss
grep -oP 'RTT: \K[\d.]+' raw_socket_test.log | tail -1  # Avg RTT

# From gateway_test.log:
grep -oP '\[\d+\] RX: \K\d+' gateway_test.log | tail -1  # Total RX
grep "Lost:" gateway_test.log | grep -A 5 "Motor 1:" | tail -1  # M1 loss
grep -oP 'RTT: \K[\d.]+' gateway_test.log | tail -1  # Avg RTT
```

---

## 📝 Metrics Collected (Both Architectures)

### ✅ Primary Metrics:
- **Packet Loss Rate** - Based on ESP32 sequence numbers
- **RTT (Round-Trip Time)** - Command to response time
- **Position Error** - Synchronization quality
- **Velocity Error** - Control loop performance

### ✅ Secondary Metrics:
- **Parse Errors** - Data corruption
- **Jitter** - Packet arrival variance
- **Throughput** - RX/TX kbps
- **Commands Failed** - Transmission reliability

---

## 🎯 Interpreting Results

### Packet Loss:
- **< 5%** - Excellent
- **5-15%** - Good
- **15-30%** - Moderate (expected with collision)
- **> 30%** - Poor (investigate ESP32 firmware)

### RTT (Round-Trip Time):
- **< 5 ms** - Excellent (ESP-NOW theoretical: 2-3ms)
- **5-10 ms** - Good
- **> 10 ms** - Poor (check USB serial baud rate)

### Position Error:
- **< 0.01 rad** - Excellent sync
- **0.01-0.05 rad** - Good sync
- **> 0.05 rad** - Poor sync (check control gains)

### Velocity Error:
- **< 0.01 rad/s** - Excellent
- **0.01-0.05 rad/s** - Good
- **> 0.05 rad/s** - Poor

---

## 🔧 Troubleshooting

### Raw Socket Shows 0 Packets:
- ✅ Check WiFi interface name: `iwconfig`
- ✅ Verify monitor mode: `iwconfig wlp1s0`
- ✅ Check ESP32 MAC addresses in code
- ✅ Ensure ESP32s are transmitting: check serial monitor

### Gateway Shows 0 Packets:
- ✅ Check serial device: `ls /dev/ttyUSB*`
- ✅ Verify gateway firmware flashed correctly
- ✅ Check baud rate (921600) matches in code and firmware
- ✅ Check gateway receives ESP-NOW (LED should blink)

### High Packet Loss (Both):
- ✅ Check ESP32 transmission rate (should be ~250 Hz)
- ✅ Verify motors are not overloading
- ✅ Check WiFi channel interference
- ✅ Reduce distance between ESP32s
- ✅ Check power supply (ESP32 brownout can cause packet loss)

### High RTT:
- ✅ Check USB cable quality (gateway)
- ✅ Verify baud rate is 921600 (gateway)
- ✅ Check WiFi interface not in power-save mode (raw socket)
- ✅ Reduce CPU load on computer

---

## 📊 Expected Performance

### Raw Socket (Direct WiFi):
```
Packet Loss:    10-30%  (collision at receiver)
RTT:            4-6 ms
Position Error: 0.01-0.02 rad
Velocity Error: 0.005-0.01 rad/s
```

### Gateway (ESP32 Bridge):
```
Packet Loss:    2-5%    (gateway buffers ESP-NOW)
RTT:            3-5 ms  (USB adds ~1ms)
Position Error: 0.008-0.015 rad
Velocity Error: 0.003-0.008 rad/s
```

**Expected Conclusion:** Gateway should have lower packet loss, slightly lower or similar RTT.

---

## ✅ Success Criteria

Before considering the comparison complete:

1. [x] Both programs compile without errors
2. [ ] Raw socket test runs for 60s without crashing
3. [ ] Gateway test runs for 60s without crashing
4. [ ] Both tests receive packets (total RX > 0)
5. [ ] Both tests calculate packet loss
6. [ ] Both tests measure RTT
7. [ ] Comparison script generates table
8. [ ] Results are reproducible (run test 3 times)

---

## 🎓 For Your Thesis

### What to Include:
1. **Methodology:** "Both architectures tested for 60 seconds under identical conditions"
2. **Metrics:** "Measured packet loss, RTT, position/velocity errors, throughput"
3. **Results:** Show the comparison table
4. **Analysis:** Explain which architecture performed better and why
5. **Recommendation:** State which architecture to use for production systems

### Key Points:
- ✅ Fair comparison (same metrics, same duration)
- ✅ Scientific rigor (reproducible, documented)
- ✅ Engineering trade-offs (performance vs complexity)
- ✅ Practical recommendations (based on data)

---

**Created:** December 11, 2025  
**Status:** ✅ Ready for testing  
**Time Required:** 5 minutes setup + 2 minutes comparison = 7 minutes total!
