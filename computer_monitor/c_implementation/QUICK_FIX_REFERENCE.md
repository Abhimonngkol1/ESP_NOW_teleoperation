# Quick Reference: RX Thread Fixes

## TL;DR - What Changed

✅ **Socket buffer increased** (200KB → 4MB) - prevents kernel drops  
✅ **RX watchdog added** - detects when packets stop  
✅ **Non-blocking mutex** - RX thread never hangs  

---

## Quick Start

### 1. Check System
```bash
./check_rx_health.sh
```

### 2. Increase Socket Buffers (if needed)
```bash
sudo sysctl -w net.core.rmem_max=8388608
sudo sysctl -w net.core.rmem_default=4194304
```

### 3. Run Program
```bash
sudo ./bilateral_teleop_full_c wlp1s0
```

### 4. Monitor (separate terminal)
```bash
./monitor_rx_health.sh
```

---

## What to Look For

### ✅ Good Signs
```
✅ Socket RX buffer: 8388608 bytes
RX: 2500 (M1:1250 M2:1250)
Last Packet: 0.234 sec ago
Status: ✅ OK
Dropped (Lock): 0
```

### ⚠️ Warning Signs
```
⚠️  RX Warning: No packets for 2.3 seconds
Dropped (Lock): 123
```

### ❌ Critical Issues
```
⚠️⚠️⚠️  RX WATCHDOG ALERT: No packets for 5.2 seconds!
⚠️  Kernel limited buffer size
```

---

## Quick Diagnostics

```bash
# Check if running
pgrep -f bilateral_teleop_full_c

# Check kernel drops
cat /proc/net/packet | grep -v "0$"

# Check CPU usage
top -H -p $(pgrep -f bilateral_teleop_full_c)

# Check logs
dmesg | tail
```

---

## Quick Fixes

### Socket buffer warning → Increase system limits (see #2 above)
### RX watchdog alert → Check ESP32s, restart program
### Mutex drops → Check control loop performance (should be < 2ms)
### Parse errors → Verify ESP32 MAC addresses in code

---

## Files Reference

| What | Where |
|------|-------|
| Main program | `bilateral_teleop_full_c.c` |
| Compiled binary | `bilateral_teleop_full_c` |
| Pre-flight check | `check_rx_health.sh` |
| Live monitoring | `monitor_rx_health.sh` |
| Full documentation | `COMPLETE_RX_FIX_SUMMARY.md` |
| Technical analysis | `RX_HANG_DIAGNOSIS.md` |

---

## One-Liner Commands

```bash
# Full rebuild and test
gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -Wextra -lm -lpthread && ./check_rx_health.sh

# System prep (run once)
sudo sysctl -w net.core.rmem_max=8388608 && sudo sysctl -w net.core.rmem_default=4194304

# Run with monitoring (two terminals needed)
# Terminal 1: sudo ./bilateral_teleop_full_c wlp1s0
# Terminal 2: ./monitor_rx_health.sh
```

---

## Key Metrics

| Metric | Good | Warning | Critical |
|--------|------|---------|----------|
| RX Rate | 500/s | < 400/s | < 100/s |
| RTT | 2-8ms | 8-20ms | > 20ms |
| Last Packet | < 1s | 1-5s | > 5s |
| Mutex Drops | 0 | < 100/min | > 100/min |

---

## Emergency Recovery

If program hangs or stops receiving:

1. Stop program: `Ctrl+C` (may need twice)
2. Kill if needed: `sudo killall -9 bilateral_teleop_full_c`
3. Check system: `./check_rx_health.sh`
4. Fix any warnings shown
5. Restart: `sudo ./bilateral_teleop_full_c wlp1s0`

---

**Last Updated**: Dec 11, 2024  
**Status**: Production Ready ✅
