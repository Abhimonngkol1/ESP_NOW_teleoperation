# RX Thread Hang Diagnosis and Fixes

## Problem Statement
`bilateral_teleop_full_c` sometimes stops receiving ESP-NOW packets after running for a while, even though `espnow_receiver` continues to work reliably.

## Root Causes Identified

### 1. **Socket Buffer Exhaustion (MOST LIKELY)**
- **Issue**: No socket buffer size increase configured
- **Symptom**: Kernel drops packets when buffer fills up, but `recvfrom()` blocks indefinitely
- **Fix**: Increase SO_RCVBUF to prevent buffer overflow

### 2. **Mutex Contention and Potential Deadlock**
- **Issue**: Control thread locks `motor1_mutex`, then `motor2_mutex` (always in that order)
- **Issue**: RX thread locks them individually based on packet MAC
- **Risk**: If timing is wrong, could cause priority inversion or lock starvation
- **Fix**: Use trylock with timeout in RX thread to avoid blocking

### 3. **No RX Watchdog**
- **Issue**: If RX thread stops processing packets, no alarm is raised
- **Fix**: Add watchdog that monitors last packet time

### 4. **Signal Handling Interrupts**
- **Issue**: EINTR handling is correct, but signals could still cause issues
- **Fix**: Already handled correctly with retry loop

### 5. **Real-time Priority Issues**
- **Issue**: RX thread at priority 99 might starve other threads
- **Fix**: Consider lowering or monitoring thread health

## Detailed Fix Implementation

### Fix 1: Increase Socket Buffer Size
```c
// In create_raw_socket(), after bind:
int bufsize = 4 * 1024 * 1024;  // 4 MB (large enough for high packet rates)
if (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize)) < 0) {
    perror("Warning: Failed to set socket buffer size");
}

// Verify actual buffer size
int actual_bufsize;
socklen_t optlen = sizeof(actual_bufsize);
getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &actual_bufsize, &optlen);
printf("✅ Socket RX buffer: %d bytes (requested %d)\n", actual_bufsize, bufsize);
```

### Fix 2: Add RX Watchdog
```c
// Global state
static double last_rx_packet_time = 0.0;

// In RX thread, after successful packet parse:
last_rx_packet_time = get_time_seconds();

// In status thread:
double rx_age = current_time - last_rx_packet_time;
if (last_rx_packet_time > 0 && rx_age > 5.0) {
    fprintf(stderr, "⚠️  RX WATCHDOG: No packets for %.1f seconds!\n", rx_age);
    // Could restart socket here or exit
}
```

### Fix 3: Non-blocking Mutex in RX Thread
```c
// Instead of pthread_mutex_lock(), use trylock with timeout
struct timespec timeout;
clock_gettime(CLOCK_REALTIME, &timeout);
timeout.tv_nsec += 1000000;  // 1ms timeout

if (pthread_mutex_timedlock(mutex, &timeout) != 0) {
    // Couldn't get lock - drop packet and continue
    pthread_mutex_lock(&stats_mutex);
    stats.packets_dropped_lock++;
    pthread_mutex_unlock(&stats_mutex);
    continue;
}
```

### Fix 4: Add Socket Statistics
```c
// Check kernel socket stats periodically
struct tcp_info info;
socklen_t info_len = sizeof(info);
if (getsockopt(sockfd, SOL_SOCKET, SO_MEMINFO, &info, &info_len) == 0) {
    // Log drops, errors, etc.
}
```

## Testing Strategy

1. **Run with strace** to see if `recvfrom()` is actually being called:
   ```bash
   sudo strace -p $(pgrep bilateral_teleop_full_c) -e trace=recvfrom
   ```

2. **Monitor socket buffer usage**:
   ```bash
   watch -n 1 'ss -anp | grep bilateral_teleop_full_c'
   ```

3. **Check for kernel drops**:
   ```bash
   watch -n 1 'cat /proc/net/packet'
   ```

4. **Monitor thread CPU usage**:
   ```bash
   top -H -p $(pgrep bilateral_teleop_full_c)
   ```

## Quick Test Commands

```bash
# 1. Check socket buffer size (default is usually 200KB)
cat /proc/sys/net/core/rmem_default
cat /proc/sys/net/core/rmem_max

# 2. Increase system-wide limits (temporary)
sudo sysctl -w net.core.rmem_max=8388608
sudo sysctl -w net.core.rmem_default=4194304

# 3. Monitor packet drops
watch -n 0.5 'cat /proc/net/packet | grep bilateral'

# 4. Check thread status
ps -eLf | grep bilateral_teleop_full_c
```

## Expected Outcomes

After fixes:
- ✅ Socket buffer never fills up (no kernel drops)
- ✅ RX watchdog alerts if packets stop
- ✅ Mutex contention tracked and minimized
- ✅ System runs indefinitely without hangs

## Implementation Priority

1. **HIGH**: Socket buffer increase (most likely fix)
2. **HIGH**: RX watchdog (early detection)
3. **MEDIUM**: Mutex trylock (prevents deadlock)
4. **LOW**: Socket stats monitoring (diagnostics)
