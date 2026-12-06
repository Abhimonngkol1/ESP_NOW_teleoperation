# Kernel Packet Drop Diagnostic - High "Own TX" Count Investigation

## Problem Summary
You observed unexpectedly high "own TX" packet counts (48,767 packets, 66.7% of total raw packets). This could be:
1. **WiFi echo/retransmissions** (packets being counted multiple times)
2. **Kernel drops** (packets dropped before recvfrom() - never actually processed)
3. **Monitor mode behavior** (seeing retransmissions, ACKs, management frames)

## What We Added

### 1. Socket Statistics via `PACKET_STATISTICS`
Added code to query kernel socket statistics using `getsockopt()` with `PACKET_STATISTICS`:

```c
struct {
    uint32_t tp_packets;      // Total packets passed to BPF filter
    uint32_t tp_drops;        // Packets DROPPED in kernel (never reached recvfrom)
    uint32_t tp_freeze_q_cnt; // Times the queue was full
} sock_stats;
```

**Key Insight**: If `tp_drops > 0`, it means:
- Packets were dropped in the **kernel receive buffer** before your code could read them
- `recvfrom()` was too slow to keep up with the packet arrival rate
- These dropped packets **never reached your stage counters**

### 2. New Diagnostic Output
On Ctrl+C, the program now prints:

```
╔════════════════════════════════════════════════════════════════════╗
║         KERNEL SOCKET STATISTICS (PACKET_STATISTICS)              ║
╚════════════════════════════════════════════════════════════════════╝
  tp_packets:      XXXXX (total packets passed to BPF)
  tp_drops:        XXXXX (packets DROPPED in kernel)
  tp_freeze_q_cnt: XXXXX (queue was full)
```

### 3. Enhanced Diagnosis Section
The diagnosis now checks for kernel drops **first** and explains:
- If drops > 10%, this is a critical performance bottleneck
- Solutions include:
  - Increasing socket buffer (already at 1MB)
  - Optimizing RX thread processing
  - Using AF_PACKET ring buffers (TPACKET_V3)
  - Checking CPU load and IRQ affinity

## What This Tells Us About "Own TX" Packets

### Scenario 1: Kernel Drops (Most Likely)
If `tp_drops` is high:
- The 48,767 "own TX" packets were **NOT actually received** by recvfrom()
- They were **dropped in the kernel** due to buffer overflow
- Your "stage1_own_packet" counter only increments for packets that **pass the MAC filter**
- This means the kernel is seeing many more packets than your code processes

**Why This Happens**:
1. WiFi monitor mode receives **ALL packets** in the air:
   - Your TX packets
   - ESP32 TX packets
   - Retransmissions
   - WiFi management frames
   - Beacons from nearby APs
   - Other devices' traffic
2. BPF filter passes ESP-NOW packets (including your own TX)
3. If recvfrom() is slow, kernel buffer fills up → packets dropped
4. The "own TX" packets you see in your counters are the **ones that made it through**

### Scenario 2: WiFi Retransmissions
If `tp_drops` is low but "own TX" is still high:
- WiFi is retransmitting your packets (due to interference, weak signal, or no ACK)
- Each retransmission is a separate packet captured by monitor mode
- You're seeing the same logical packet multiple times

### Scenario 3: Monitor Mode Echo
Some WiFi drivers echo transmitted packets back through the RX path:
- You send 1 packet
- Driver also feeds it to the RX path
- You receive 2 copies (1 real, 1 echo)

## How to Diagnose

### Step 1: Run the Updated Code
```bash
sudo ./bilateral_teleop_full_cv1 wlp1s0
# Wait 30 seconds, then press Ctrl+C
```

### Step 2: Check Socket Statistics
Look at the new output:
- **If `tp_drops > 0`**: Kernel drops are the issue (buffer overflow)
- **If `tp_drops == 0`**: All packets reached recvfrom() (no kernel drops)

### Step 3: Compare Counts
```
tp_packets = Total packets passed to BPF (kernel's view)
stage1_raw_packets = Total packets received by recvfrom() (your code's view)

If tp_packets > stage1_raw_packets:
  → tp_drops packets were lost in kernel
  → This explains the discrepancy
  
If tp_packets ≈ stage1_raw_packets:
  → No kernel drops
  → High "own TX" count is real (WiFi retransmissions or echo)
```

## Solutions

### If Kernel Drops Are the Issue:
1. **Increase socket buffer** (already at 1MB, but can try more):
   ```c
   int bufsize = 4 * 1024 * 1024;  // 4 MB
   setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize));
   ```

2. **Optimize RX thread** (reduce processing time per packet):
   - Move expensive operations (parsing, logging) to a separate thread
   - Use lockless data structures

3. **Use AF_PACKET ring buffers** (zero-copy):
   ```c
   setsockopt(fd, SOL_PACKET, PACKET_VERSION, TPACKET_V3);
   ```

4. **Pin RX thread to dedicated CPU core**:
   ```bash
   sudo taskset -c 2 ./bilateral_teleop_full_cv1 wlp1s0
   ```

### If WiFi Retransmissions Are the Issue:
1. **Improve WiFi signal strength**:
   - Move ESP32s closer to PC
   - Remove obstacles
   - Use external antenna

2. **Reduce interference**:
   - Change WiFi channel
   - Turn off other 2.4 GHz devices

3. **Check ESP32 firmware**:
   - Ensure ACKs are being sent/received
   - Verify ESP-NOW retransmission settings

### If Driver Echo Is the Issue:
1. **Check driver behavior**:
   ```bash
   sudo tcpdump -i wlp1s0 -n -e | grep "own MAC"
   ```
   - If you see your own TX packets twice, driver echo is confirmed

2. **Filter earlier** (already done with BPF, but can add hardware filter):
   ```c
   // Set hardware filter to only receive (no TX echo)
   // Requires driver support
   ```

## Expected Results After Fix

### Good System (No Kernel Drops):
```
tp_packets:      10000
tp_drops:        0
tp_freeze_q_cnt: 0

stage1_raw_packets: 10000
stage_own_packet:   100 (1% - normal TX rate)
```

### Bad System (Kernel Drops):
```
tp_packets:      100000
tp_drops:        50000 (50% loss!)
tp_freeze_q_cnt: 123

stage1_raw_packets: 50000
stage_own_packet:   30000 (60% - high but many dropped)
```

## Key Takeaway
The socket statistics will tell us if packets are being **dropped before recvfrom()** or if they're **actually being received and filtered**. This is critical for understanding the high "own TX" count.

## Next Steps
1. Run the updated code and check the new diagnostic output
2. Report the socket statistics (tp_packets, tp_drops, tp_freeze_q_cnt)
3. Based on the results, we can determine if:
   - Kernel drops are the root cause → optimize RX thread
   - No kernel drops → investigate WiFi retransmissions or driver echo

---
**File Modified**: `bilateral_teleop_full_cv1.c`
**Key Addition**: Socket statistics query using `PACKET_STATISTICS`
**Compile**: `gcc -o bilateral_teleop_full_cv1 bilateral_teleop_full_cv1.c -O3 -Wall -Wextra -lm -lpthread`
**Run**: `sudo ./bilateral_teleop_full_cv1 wlp1s0`
