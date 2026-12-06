# WiFi Dongle Packet Reception Issue - Diagnosis Guide

**Problem**: `test_any_wifi.py` receives packets, but `monitor_with_metrics.py` barely receives any

---

## Quick Diagnosis

### Step 1: Run diagnostic tool
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo python3 diagnose_espnow_packets.py wlp1s0
```

This will run for 10 seconds and show:
- How many packets ESPythoNOW actually receives
- Packet sizes and source MACs
- The Scapy filter being used

**Expected result**: ~1000-5000 packets (2 motors @ 500Hz for 10 seconds)

---

## Common Issues & Solutions

### Issue 1: ESPythoNOW Filter Too Restrictive

**Symptom**: `test_any_wifi` sees packets, but ESPythoNOW doesn't

**Cause**: The Scapy BPF filter in ESPythoNOW checks for ESP-NOW vendor OUI `0x7f18fe34`

**Check**:
```python
# In monitor_with_metrics.py output, look for:
📡 Scapy filter: ((type 0 subtype 0xd0 and wlan[24:4]=0x7f18fe34) or ...)
```

**Solution**: Verify ESP32 packets have correct ESP-NOW header

---

### Issue 2: Wrong Packet Size

**Symptom**: Callback receives packets but they're wrong size

**Expected**: 24 bytes (MotorState struct)
```c
struct MotorState {
  uint8_t motor_id;      // 1 byte
  uint16_t seq_num;      // 2 bytes  
  uint8_t padding;       // 1 byte
  uint32_t timestamp_us; // 4 bytes
  float position;        // 4 bytes
  float velocity;        // 4 bytes
  float torque;          // 4 bytes
} __attribute__((packed)); // Total: 20 bytes, but ESPythoNOW reports 24
```

**Check monitor output**:
```
📦 CALLBACK #1: from=A8:42:E3:CA:2D:E4, to=FF:FF:FF:FF:FF:FF, len=??
⚠️  Ignoring packet: wrong size ?? (expected 24)
```

**Solution**: If packets are different size:
1. Check ESP32 struct definition matches
2. Check for padding/alignment issues
3. Verify ESP-NOW payload size

---

### Issue 3: Interface Not in Monitor Mode

**Symptom**: No packets at all (even in diagnostic)

**Check**:
```bash
iwconfig wlp1s0
# Should show: Mode:Monitor
```

**Solution**:
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo bash prep.sh wlp1s0 1
```

---

### Issue 4: Wrong WiFi Channel

**Symptom**: Some packets received but very few

**ESP32s must match computer's channel**

**Check ESP32 setup**:
```cpp
esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);  // Channel 1
```

**Check computer**:
```bash
iwlist wlp1s0 channel
# Should show current: 1
```

**Change channel**:
```bash
sudo iwconfig wlp1s0 channel 1
```

---

### Issue 5: ESP32s Not Transmitting

**Symptom**: Diagnostic shows 0 packets from ESP32 MACs

**Check**: Open ESP32 serial monitors
```bash
pio device monitor -p /dev/ttyUSB0 -b 115200  # Motor 1
pio device monitor -p /dev/ttyUSB1 -b 115200  # Motor 2
```

**Look for**:
```
📊 M1: TX=5000 RX=1000 ERR=0
```

If TX count isn't increasing → ESP32 send error

---

### Issue 6: Python Processing Too Slow (500Hz overload)

**Symptom**: Callback receives packets but processing drops them

**At 500Hz per motor = 1000 packets/sec = 1ms per packet**
Python must process each packet in <1ms

**Check**:
```
📦 Queue Status: 4523/5000 (90.5%)
  ⚠️  WARNING: Queue filling up!
```

**Solution**: The code is already optimized, but:
1. Reduce print frequency (already done: every 100 packets)
2. Disable packet analyzer if enabled
3. Consider reducing ESP32 rate if needed

---

## Step-by-Step Diagnosis Procedure

### 1. Verify Hardware Setup
```bash
# Check interface exists and is up
ip link show wlp1s0

# Check it's in monitor mode
iwconfig wlp1s0

# Check channel
iw dev wlp1s0 info
```

### 2. Test Raw Packet Reception
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo python3 test_any_wifi.py wlp1s0
# Should show packets scrolling
# Press Ctrl+C after 5 seconds
```

### 3. Test ESPythoNOW Reception
```bash
sudo python3 diagnose_espnow_packets.py wlp1s0
# Wait 10 seconds
# Check summary: should see ~1000-5000 packets
```

### 4. Test Full Monitor (with debug output)
```bash
sudo python3 monitor_with_metrics.py
# Will now print first 20 packets received
# Look for:
#   📦 CALLBACK #1: from=A8:42:E3:CA:2D:E4, to=FF:FF:FF:FF:FF:FF, len=24
```

---

## Debug Output Interpretation

### Good Output:
```
📡 Scapy filter: ((type 0 subtype 0xd0 and wlan[24:4]=0x7f18fe34 ...) and wlan src ! ...)
✅ ESPythoNOW started

📦 CALLBACK #1: from=A8:42:E3:CA:2D:E4, to=FF:FF:FF:FF:FF:FF, len=24
   First 4 bytes (hex): 01001e00
📦 CALLBACK #2: from=AC:67:B2:2A:7A:40, to=FF:FF:FF:FF:FF:FF, len=24
   First 4 bytes (hex): 02001f00
...
M1: raw=0.123 filt=0.121, vel=0.003, loss=0.02%
M2: raw=-0.056 filt=-0.055, vel=-0.001, loss=0.01%
```

### Bad Output (Filter Issue):
```
📡 Scapy filter: ... (looks correct)
✅ ESPythoNOW started

(No callback messages at all!)

M1: raw=0.000 filt=0.000, vel=0.000, loss=0.00%
(Nothing changes)
```

### Bad Output (Wrong Size):
```
📦 CALLBACK #1: from=A8:42:E3:CA:2D:E4, to=FF:FF:FF:FF:FF:FF, len=20
⚠️  Ignoring packet: wrong size 20 (expected 24)
📦 CALLBACK #2: from=AC:67:B2:2A:7A:40, to=FF:FF:FF:FF:FF:FF, len=20
⚠️  Ignoring packet: wrong size 20 (expected 24)
```

---

## Expected Packet Rate

| Mode | Motor1 TX | Motor2 TX | Total RX | Computer TX | Total |
|------|-----------|-----------|----------|-------------|-------|
| **Current (500Hz)** | 500 Hz | 500 Hz | 1000 Hz | 400 Hz | 1400 pkt/s |
| Old (20Hz) | 20 Hz | 20 Hz | 40 Hz | 100 Hz | 140 pkt/s |

**At 500Hz**: Should see ~5000 packets in 10-second diagnostic test

---

## Quick Fixes

### If ESPythoNOW Filter Issue:
Edit `ESPythoNOW.py` line ~90 to be less restrictive (temporary test):
```python
# Temporarily bypass ESP-NOW OUI check
self.filter = "(type 0 subtype 0xd0) and wlan src ! %s" % self.local_mac
```

### If Wrong Packet Size:
Check ESP32 code - should send 24 bytes:
```cpp
esp_now_send(broadcastAddress, (uint8_t*)&currentState, sizeof(currentState));
Serial.printf("Sent %d bytes\n", sizeof(currentState));
```

---

## Summary Checklist

- [ ] Interface in monitor mode (iwconfig shows "Mode:Monitor")
- [ ] Channel set correctly (ESP32s and computer on channel 1)
- [ ] `test_any_wifi.py` receives packets
- [ ] `diagnose_espnow_packets.py` receives ~1000+ packets in 10s
- [ ] Packet size is 24 bytes
- [ ] ESP32s show increasing TX count in serial
- [ ] Monitor shows callback messages for first 20 packets
- [ ] Monitor starts receiving motor state updates

---

## Contact Points for Further Debug

Run these and share output:
```bash
# 1. Interface status
iwconfig wlp1s0

# 2. ESPythoNOW diagnostic
sudo python3 diagnose_espnow_packets.py wlp1s0

# 3. Monitor first 30 seconds (with debug output)
timeout 30 sudo python3 monitor_with_metrics.py
```
