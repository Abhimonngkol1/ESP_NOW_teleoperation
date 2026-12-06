# Quick Start - Adaptive Unilateral Control

## Run This Command:

```bash
sudo ./run_unilateral_adaptive.sh
```

## What It Does:

✅ Automatically finds your WiFi interface  
✅ Sets up monitor mode on channel 1  
✅ Compiles the program if needed  
✅ Shows ESP32 setup instructions  
✅ Runs the adaptive control program  
✅ Auto-detects ESP32 packet rate (750/1000/1250/1500 Hz)  
✅ Cleans up when you exit (Ctrl+C)  

## ESP32 Setup (Do This First):

**Terminal 1 - Flash ESP32:**
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio run -e esp32dev -t upload
```

**Terminal 2 - Start ESP32 Benchmark:**
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio device monitor -e esp32dev
# Press 's' when ready
```

**Terminal 3 - Run PC Program:**
```bash
cd /mnt/hgfs/bilateral_teleop
sudo ./run_unilateral_adaptive.sh
# Press ENTER when ESP32 is running
```

## Expected Output:

**ESP32 (Terminal 2):**
```
[TEST 1/6] Starting 250 Hz raw packet test...
[250 Hz] 1/30 sec | Sent: 250 | RX: 245
[250 Hz] 2/30 sec | Sent: 500 | RX: 492
```

**PC (Terminal 3):**
```
[Rate Detected] 250 Hz
[5s] Rate=250Hz | RX=1250 Loss=0.2% | Pos=0.012 Vel=0.003 Torque=0.095

[Rate Detected] 500 Hz
[35s] Rate=500Hz | RX=17500 Loss=0.1% | Pos=0.008 Vel=0.002 Torque=0.064
```

## Stop:
Press `Ctrl+C` in both terminals when done (after ~3 minutes for full test)

## Troubleshooting:

**No packets received?**
- Check ESP32 MAC address matches in code (A8:42:E3:CA:2D:E4)
- Make sure ESP32 benchmark is running (press 's')
- Keep ESP32 within 1-2 meters of PC

**High packet loss?**
- Move ESP32 closer
- Turn off other 2.4 GHz devices
- Close browser/heavy programs
