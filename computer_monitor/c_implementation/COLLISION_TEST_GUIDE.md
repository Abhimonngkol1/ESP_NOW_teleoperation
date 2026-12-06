# Packet Collision Test - Quick Reference

## What This Tests

Your theory: **TX and RX packets collide in WiFi, causing 35% packet loss**

This test isolates TX and RX to see if simultaneous operation causes the loss.

## Quick Run

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
./run_collision_test.sh
```

The script will:
1. Set up WiFi in monitor mode automatically
2. Run 3 tests (30 seconds each)
3. Show results with packet loss percentages

## The Three Tests

### Test 1: RX Only (Receive ESP32 packets, no TX)
```
Expected behavior:
- LOW packet loss (<5%) = WiFi reception is good
- HIGH packet loss (>20%) = WiFi interference or ESP32 issue
```

### Test 2: TX Only (Send commands, don't process RX)
```
Expected behavior:
- Should see your own TX packets echoed back
- Confirms TX is working
- No packet loss calculation (nothing to compare)
```

### Test 3: Basic PID (Simple bilateral control)
```
Expected behavior:
- If loss is SAME as RX-only = No collision problem! ✅
- If loss is HIGHER than RX-only = TX/RX collision! 🔴
```

## Interpreting Results

### Scenario A: No Collision
```
RX Only:    5% loss
TX Only:    (TX working)
Basic PID:  6% loss  ← Same as RX only!
```
**Conclusion**: TX and RX don't interfere. Packet loss is due to WiFi quality, not collision.

### Scenario B: Collision Confirmed
```
RX Only:    5% loss
TX Only:    (TX working)
Basic PID:  35% loss  ← Much higher! 🔴
```
**Conclusion**: TX interferes with RX! This is the collision you suspected.

**Solutions**:
1. Use separate WiFi channel (ESP32 on ch1, PC on ch6)
2. Time-division multiple access (TDMA) - take turns
3. Reduce TX rate (send commands at 250 Hz instead of 500 Hz)
4. Better WiFi dongle with full-duplex support

### Scenario C: ESP32 Issue
```
RX Only:    35% loss  ← High even without TX!
TX Only:    (TX working)
Basic PID:  36% loss
```
**Conclusion**: Not a collision issue. ESP32 is dropping packets at the source.

**Check**:
- ESP32 serial output for buffer overflow
- ESP32 CPU usage
- ESP32 transmission rate settings

## Manual Run (Step by Step)

If the script doesn't work, run manually:

```bash
# 1. Setup WiFi
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
sudo iwconfig wlp1s0 channel 1

# 2. Compile
gcc -o test_collision test_collision.c -O3 -Wall -Wextra -lm -lpthread

# 3. Test RX only (30 seconds)
sudo timeout 30 ./test_collision wlp1s0 rx
# Look at packet loss percentage

# 4. Test TX only (30 seconds)
sudo timeout 30 ./test_collision wlp1s0 tx
# Verify TX is working

# 5. Test PID (30 seconds)
sudo timeout 30 ./test_collision wlp1s0 pid
# Compare loss to RX-only test
```

## What To Report

After running the tests, note:

1. **RX Only packet loss**: ____%
2. **TX Only verification**: Working? Y/N
3. **PID packet loss**: ____%
4. **Difference**: PID loss - RX loss = ____%

If difference > 10%, collision is confirmed!

## ESP32 Configuration

Make sure ESP32 is:
- Sending at ~200 Hz (not faster)
- Using ESP-NOW (not classic WiFi)
- On channel 1
- Not in power-save mode

Check with:
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware
pio device monitor
```

## Troubleshooting

### "bind: No such device"
WiFi not in monitor mode. Run:
```bash
sudo ifconfig wlp1s0 down
sudo iwconfig wlp1s0 mode monitor
sudo ifconfig wlp1s0 up
iwconfig wlp1s0  # Verify shows "Mode:Monitor"
```

### "Compilation failed"
Missing source file. Make sure you have:
- `test_collision.c`

In the `c_implementation/` directory.

### "No packets received"
ESP32 not transmitting. Check:
```bash
# In separate terminal:
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./espnow_receiver wlp1s0
# Should see packets
```

## Quick Test (1 Minute)

Just want to verify collision theory quickly?

```bash
# Setup
sudo ifconfig wlp1s0 down && sudo iwconfig wlp1s0 mode monitor && sudo ifconfig wlp1s0 up && sudo iwconfig wlp1s0 channel 1

# RX only (10 sec)
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo timeout 10 ./test_collision wlp1s0 rx

# Note the packet loss %

# PID mode (10 sec)
sudo timeout 10 ./test_collision wlp1s0 pid

# Compare the two loss percentages
# If PID is 20%+ higher → collision confirmed!
```

---

**Files**:
- `test_collision.c` - Test program
- `run_collision_test.sh` - Automated test runner
- `COLLISION_TEST_GUIDE.md` - This guide

**Status**: ✅ Ready to test your collision theory!
