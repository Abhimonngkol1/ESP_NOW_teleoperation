# Socket Timeout Fix - Prevent recvfrom() Hang

## Problem
Program receives packets initially, then **stops receiving after a while**. RX thread appears to hang.

## Root Cause
`recvfrom()` **blocks indefinitely** waiting for packets. When packet flow is interrupted (even briefly), the RX thread hangs forever with no way to detect the issue.

## Why This Happens

**Default behavior of recvfrom():**
```c
len = recvfrom(sockfd, buffer, MAX_PACKET_LEN, 0, NULL, NULL);
// If no packets arrive, this BLOCKS FOREVER
// Thread is stuck waiting, no timeout, no escape
```

**When packet flow stops:**
1. ESP32 briefly stops sending (WiFi glitch, power issue, etc.)
2. Socket buffer empties
3. `recvfrom()` blocks waiting for next packet
4. **Thread hangs forever**, even if packets resume later

## Solution: Socket Receive Timeout

Add a 1-second timeout to the socket:

```c
struct timeval tv;
tv.tv_sec = 1;   // 1 second timeout
tv.tv_usec = 0;
setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
```

Now `recvfrom()` behavior:
```c
len = recvfrom(sockfd, buffer, MAX_PACKET_LEN, 0, NULL, NULL);
// If no packets for 1 second:
//   - Returns -1
//   - Sets errno = EAGAIN or EWOULDBLOCK
//   - Can check and continue, not stuck!
```

## Changes Made

### 1. Added Socket Timeout in create_raw_socket()
```c
// Set 1-second receive timeout
struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
```

### 2. Handle Timeout in RX Thread
```c
if (len < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        // Socket timeout - NORMAL, just means no packets for 1 sec
        printf("[RX] Socket timeout - no packets for 1 sec\n");
        continue;  // Keep trying
    }
    // ... handle other errors ...
}
```

### 3. Added Debug Output
- Loop counter to show RX thread is alive
- Timeout warnings when no packets arrive
- Byte count when packets are received

## How It Works Now

**Normal operation** (packets flowing):
```
[RX] Loop 100 - received 103 bytes
[RX] Loop 200 - received 103 bytes
[RX] Loop 300 - received 103 bytes
...
```

**When packets stop** (ESP32 issue, WiFi glitch):
```
[RX] Loop 1000 - calling recvfrom...
[RX] Socket timeout - no packets for 1 sec (loop 1000)
[RX] Loop 2000 - calling recvfrom...
[RX] Socket timeout - no packets for 1 sec (loop 2000)
...
```

**When packets resume**:
```
[RX] Loop 3100 - received 103 bytes
[RX] Loop 3200 - received 103 bytes
...
```

The RX thread **never hangs**, always responsive!

## Testing

```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
sudo ./bilateral_teleop_full_c wlp1s0
```

**Expected**:
- Should receive packets continuously
- If ESP32 stops, will show timeout warnings (not hang!)
- When ESP32 resumes, packets flow again
- RX thread always alive

**To test timeout behavior**:
1. Start program
2. Unplug ESP32 (packets stop)
3. Watch for timeout messages every 1 second
4. Plug ESP32 back in (packets resume)
5. Program continues normally!

## Why espnow_receiver Didn't Need This

`espnow_receiver` is single-threaded and user-controlled:
- User presses Ctrl+C to stop
- No threads depending on RX
- Blocking is acceptable (user sees it's stuck)

`bilateral_teleop_full_c` is multi-threaded:
- Control thread needs to know if RX stops
- Other threads depend on packet flow
- Silent hang is catastrophic
- **Timeout is essential!**

## Benefits

✅ RX thread never hangs indefinitely  
✅ Detects when packet flow stops  
✅ Recovers automatically when packets resume  
✅ Debug output shows exactly what's happening  
✅ No manual intervention needed  

---

**Status**: ✅ Socket timeout IMPLEMENTED  
**Date**: December 11, 2024  
**Key Principle**: Never block indefinitely - always use timeouts!
