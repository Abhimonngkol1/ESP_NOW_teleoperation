# 🔬 ESP32 Struct Debug Test - Quick Guide

## What We're Doing

We're sending a test packet with **known values** from the ESP32, capturing the raw bytes, and comparing them to figure out the exact struct layout.

## Current Status

✅ Struct debug receiver compiled and working  
✅ WiFi in monitor mode  
⚠️ **NEXT STEP:** Flash test firmware to ESP32

---

## Step 1: Flash Test Firmware

The test firmware (`test_struct_debug.cpp`) sends a packet with these known values:

```
motor_id:     0xAA (170)
seq_num:      0xBBCC (48076)
padding:      0xDD (221)
timestamp_us: 0xEEEEEEEE (4008636142)
position:     1.5
velocity:     2.5
torque:       3.5
```

### Flash Commands:

**Option A: Automatic (Recommended)**
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -t upload && pio device monitor
```

**Option B: Manual Steps**
```bash
# 1. Build
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run

# 2. Upload
pio run -t upload

# 3. Monitor (to see ESP32 output)
pio device monitor
```

### What You'll See on ESP32 Serial Monitor:

```
========================================
ESP32 Struct Debug Test Firmware
========================================
ESP32 MAC Address: XX:XX:XX:XX:XX:XX
✅ ESP-NOW initialized
✅ Broadcast peer added

========================================
Test Packet Values:
========================================
motor_id:      0xAA (170)
seq_num:       0xBBCC (48076)
padding:       0xDD (221)
timestamp_us:  0xEEEEEEEE (4008636142)
position:      1.50 (0x3FC00000)
velocity:      2.50 (0x40200000)
torque:        3.50 (0x40600000)

Total packet size: 20 bytes

========================================
Expected Raw Bytes (in order):
========================================
Byte  0: 0xAA (170)
Byte  1: 0xCC (204)
Byte  2: 0xBB (187)
...

========================================
Sending test packet every 1 second...
========================================

📤 Test packet sent
✅ Packet send status: Success
```

---

## Step 2: Run Struct Debug Receiver (Already Done!)

The receiver is ready. After flashing the ESP32, run:

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./struct_debug_receiver wlp1s0
```

You should see the test packet analysis with all the known values identified!

---

## Step 3: Compare Results

The receiver will show:
1. **Raw bytes** - The actual bytes received
2. **Field identification** - Which bytes match our known values
3. **Struct layout** - The reconstructed C struct definition

Example output:
```
Byte  0: 0xAA (170) │ ✓ motor_id
Byte  1: 0xCC (204) │ ✓ seq_num (LSB)
Byte  2: 0xBB (187) │ ✓ seq_num (MSB)
Byte  3: 0xDD (221) │ ✓ padding byte
...
```

---

## Step 4: Update C Code

Once we know the exact byte layout, we'll update `bilateral_teleop_full_cv1.c` with the correct struct definition!

---

## Troubleshooting

### "No device found"
- Check USB cable connection
- Run `pio device list` to see connected devices
- Try different USB port

### "Permission denied"
- Add yourself to dialout group: `sudo usermod -a -G dialout $USER`
- Logout and login again
- Or use sudo: `sudo pio run -t upload`

### "Already in use"
- Close any serial monitors
- Check: `sudo lsof | grep ttyUSB`
- Kill processes using the port

### Receiver shows wrong packets
- Make sure you flashed the **test firmware** (`test_struct_debug.cpp`)
- Check that `platformio.ini` has: `+<test_struct_debug.cpp>`
- The packet should be **20 bytes**, not 83 bytes!

---

## Files Created

1. **ESP32 Test Firmware:**
   - `/mnt/hgfs/bilateral_teleop/esp_firmware/src/test_struct_debug.cpp`
   - Sends known test packet every 1 second

2. **C Debug Receiver:**
   - `/mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/struct_debug_receiver.c`
   - Analyzes raw bytes and reconstructs struct layout

3. **Helper Scripts:**
   - `/mnt/hgfs/bilateral_teleop/flash_struct_test.sh` - Automated flash script
   - `/mnt/hgfs/bilateral_teleop/run_struct_test.sh` - Complete test automation

---

## Ready to Go!

1. ✅ Receiver is compiled and ready
2. ✅ WiFi is in monitor mode
3. **→ Flash the test firmware to ESP32**
4. **→ Run receiver and analyze results**
5. **→ Update C struct definition**

**Let's flash the ESP32 now!** 🚀
