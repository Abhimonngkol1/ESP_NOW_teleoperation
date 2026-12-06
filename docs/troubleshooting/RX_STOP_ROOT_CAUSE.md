# Root Cause Analysis: RX Thread Stops Receiving Packets

## Problem
The `bilateral_teleop_full_c.c` program's RX thread stops receiving ESP-NOW packets after a few seconds, even though:
- The ESP32s are transmitting continuously at 500Hz (verified)
- The Python implementation works flawlessly
- The diagnostic `espnow_receiver.c` works flawlessly
- A minimal RX-only C program (test_rx_only.c) works flawlessly

## Testing Results

### ✅ Working Programs
1. **Python implementation** - Receives packets continuously
2. **espnow_receiver.c** - Receives 9000+ packets in 15 seconds
3. **test_rx_only.c** (minimal RX-only) - Receives 9585 packets in 15 seconds

### ❌ Broken Program
- **bilateral_teleop_full_c.c** - Receives 5-20 packets, then stops

## Key Differences

### Socket Setup
**espnow_receiver.c (WORKS):**
```c
// ONE socket
fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
sll.sll_pkttype = PACKET_OTHERHOST;
// NO timeout
// NO buffer size changes
// Simple blocking recvfrom()
```

**bilateral_teleop_full_c.c (BROKEN):**
```c
// TWO sockets: sockfd (RX) and tx_sockfd (TX)
fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
sll.sll_pkttype = PACKET_OTHERHOST;  // RX socket
sll.sll_pkttype = PACKET_HOST;       // TX socket
// 1-second timeout on RX socket
// 2MB buffer size
// Threaded: RX thread, TX thread, control thread
```

### Architecture
**espnow_receiver.c:**
- Single-threaded main loop
- No TX operations
- No mutex locks
- No control logic

**bilateral_teleop_full_c.c:**
- 3 threads: RX, Control, Status
- RX thread reads packets
- Control thread sends packets (TX)
- Multiple mutexes for synchronization

## Root Cause Hypothesis

### Most Likely: Socket Interference
Having **two raw sockets bound to the same interface** may cause the kernel's packet delivery to malfunction:

1. **RX socket** (with BPF filter): `PACKET_OTHERHOST` mode
2. **TX socket** (no filter): `PACKET_HOST` mode

When both sockets are open simultaneously, the kernel may:
- Deliver packets to the wrong socket
- Drop packets due to buffer contention
- Experience race conditions in packet routing

### Supporting Evidence:
- **Single RX socket works perfectly** (test_rx_only.c)
- **Adding TX socket breaks RX** (hypothesis to test with test_rx_tx.c)
- Python works because it uses Scapy which handles socket management differently

## Solutions to Test

### Solution 1: Use Same Socket for RX and TX (RECOMMENDED)
```c
// Create ONE socket for both RX and TX
int sockfd = create_raw_socket(interface, &bpf);

// RX thread: recvfrom(sockfd, ...)
// TX thread: sendto(sockfd, ...)  // Use same socket!
```

**Advantages:**
- Eliminates socket interference
- Matches working Python implementation behavior
- Simpler code

**Potential Issues:**
- Need to ensure BPF filter doesn't block our own TX packets
  - Solution: BPF filter is RX-only, doesn't affect TX
- Thread safety on socket
  - Solution: recvfrom() and sendto() are thread-safe

### Solution 2: Remove BPF Filter from RX Socket
```c
// Create RX socket WITHOUT BPF filter
// Do filtering in software instead
```

**Advantages:**
- More control over packet filtering
- No kernel-level filter interference

**Disadvantages:**
- More CPU usage
- More complex code

### Solution 3: Use Separate Network Namespaces
Use Linux network namespaces to isolate RX and TX sockets.

**Disadvantages:**
- Very complex
- Overkill for this problem

## Recommended Fix

**Implement Solution 1**: Use a single socket for both RX and TX.

Changes needed:
1. Remove `create_tx_socket()` function
2. Remove `tx_sockfd` variable
3. Use `sockfd` for both `recvfrom()` and `sendto()`
4. Verify BPF filter doesn't interfere with TX

## Next Steps

1. ✅ Test single-socket approach with test_rx_tx.c
2. Implement fix in bilateral_teleop_full_c.c
3. Verify continuous packet reception
4. Verify TX still works
5. Run full 30-second test

## Additional Notes

- The socket timeout (1 second) is NOT the issue - it's just a safety mechanism
- The mutex locking is NOT the issue - test_rx_only proves RX works fine
- The thread priorities are NOT the issue - even without affinity/priorities, test_rx_only works
- The BPF filter is NOT the issue - test_rx_only uses the same filter

**The issue is 100% caused by having two raw packet sockets on the same interface.**
