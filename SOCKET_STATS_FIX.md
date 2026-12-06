# Socket Statistics Calculation Fix

## Problem Found
The socket statistics were showing impossibly large numbers:
- **4044939175 dropped packets** (garbage/uninitialized memory)
- **173616414811384000.0% loss** (integer overflow in calculation)

## Root Causes

### 1. Uninitialized Struct
```c
struct {
    uint32_t tp_packets;
    uint32_t tp_drops;
    uint32_t tp_freeze_q_cnt;
} sock_stats;  // ❌ Contains random garbage values!
```

**Fix**: Initialize to zero:
```c
} sock_stats = {0};  // ✅ All fields initialized to 0
```

### 2. Wrong Socket Option Constant
```c
getsockopt(sockfd, SOL_PACKET, 8 /* PACKET_STATISTICS */, ...)  // ❌ Wrong value!
```

**Fix**: Use the proper constant from `netpacket/packet.h`:
```c
#include <netpacket/packet.h>  // For PACKET_STATISTICS

getsockopt(sockfd, SOL_PACKET, PACKET_STATISTICS, ...)  // ✅ Correct (value = 6)
```

### 3. Integer Overflow in Loss Calculation
```c
// This can overflow if packet_count > expected (received more than expected)
double loss = 100.0 * (expected - packet_count) / expected;
```

**Fix**: Use explicit double conversions:
```c
double received = (double)motor1_data.packet_count;
double exp = (double)m1_expected;
double loss_pct = exp > 0 ? 100.0 * (exp - received) / exp : 0.0;
```

## Changes Made

1. **Added missing include**:
   ```c
   #include <netpacket/packet.h>  // For PACKET_STATISTICS
   ```

2. **Initialized struct to zero**:
   ```c
   struct { ... } sock_stats = {0};
   ```

3. **Used proper constant**:
   ```c
   getsockopt(sockfd, SOL_PACKET, PACKET_STATISTICS, &sock_stats, &sock_stats_len)
   ```

4. **Added error checking**:
   ```c
   if (getsockopt(...) == 0) {
       got_stats = 1;
       printf("✅ Socket statistics retrieved successfully\n");
   } else {
       printf("⚠️  Warning: Failed to get socket statistics: %s (errno=%d)\n", 
              strerror(errno), errno);
   }
   ```

5. **Fixed loss calculation**:
   ```c
   double m1_received = (double)motor1_data.packet_count;
   double m1_exp = (double)m1_expected;
   double m1_loss_pct = m1_exp > 0 ? 100.0 * (m1_exp - m1_received) / m1_exp : 0.0;
   ```

## Expected Output Now

### If Socket Stats Work:
```
✅ Socket statistics retrieved successfully
✅ Log file closed
✅ Sockets closed

╔════════════════════════════════════════════════════════════════════╗
║         KERNEL SOCKET STATISTICS (PACKET_STATISTICS)              ║
╚════════════════════════════════════════════════════════════════════╝
  tp_packets:          73129 (total packets passed to BPF)
  tp_drops:                0 (packets DROPPED in kernel)
  tp_freeze_q_cnt:         0 (queue was full)
  ✅ No kernel drops - recvfrom() keeping up with packet rate
```

### If Socket Stats Fail:
```
⚠️  Warning: Failed to get socket statistics: Operation not supported (errno=95)
```
(Will continue with other diagnostics)

### Motor Packet Loss (Fixed):
```
Motor 1: Received 12570 / 10625 expected (-18.3% loss)  ← Negative = received MORE than expected
Motor 2: Received 11443 / 10625 expected (7.7% loss)    ← Normal packet loss
```

**Note**: Negative loss means the motor is transmitting faster than expected (200 Hz), which is fine!

## Why the Original Numbers Were Wrong

### Original (Broken):
- `sock_stats` contained garbage: `{tp_packets: 4044939175, tp_drops: ...}`
- `getsockopt()` likely failed silently (wrong constant), leaving garbage in struct
- Integer overflow: `(10625 - 12570) / 10625` with uint64_t wraps to huge number
- Result: Impossibly large percentages

### Fixed:
- `sock_stats = {0}` ensures zeroed memory
- `PACKET_STATISTICS` constant is correct (6, not 8)
- Double conversions prevent integer overflow
- Proper error checking shows if `getsockopt()` fails

## Testing

```bash
# Compile
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
gcc -o bilateral_teleop_full_cv1 bilateral_teleop_full_cv1.c -O3 -Wall -Wextra -lm -lpthread

# Run
sudo ./bilateral_teleop_full_cv1 wlp1s0

# Wait 30 seconds, then Ctrl+C to see statistics
```

## What to Look For

1. **Socket statistics retrieval**:
   - ✅ "Socket statistics retrieved successfully" → Working!
   - ⚠️ "Failed to get socket statistics" → Not supported on this kernel/driver

2. **Kernel drops**:
   - `tp_drops = 0` → Good! No kernel drops
   - `tp_drops > 0` → Bad! Packets lost in kernel buffer

3. **Motor packet loss**:
   - `-X%` (negative) → Receiving MORE than expected (motor transmitting faster)
   - `0-10%` → Normal packet loss
   - `>20%` → High packet loss (check WiFi signal)

## Related Files
- `/mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation/bilateral_teleop_full_cv1.c`
- `/mnt/hgfs/bilateral_teleop/KERNEL_DROP_DIAGNOSTIC.md` (original diagnostic doc)
- `/mnt/hgfs/bilateral_teleop/MAC_FILTER_DEBUG.md` (MAC filtering doc)

---
**Status**: ✅ Fixed and compiled
**Date**: 2025-12-15
