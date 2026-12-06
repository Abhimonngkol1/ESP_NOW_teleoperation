# TDMA Timing Strategy for Bilateral Teleoperation

## Problem
- Two ESP32s transmitting on same channel cause packet collisions
- ESPythoNOW library can't handle simultaneous packets
- Need synchronized bilateral control with minimal latency

## Solution: Time Division Multiple Access (TDMA) with Hardware Timer

### Timing Scheme (20Hz = 50ms period)

```
Time:     0ms        25ms       50ms       75ms       100ms
          |----------|----------|----------|----------|
Motor 1:  [TX] [RX]  [ wait ]   [TX] [RX]  [ wait ]
Motor 2:  [ wait ]   [TX] [RX]  [ wait ]   [TX] [RX]
Monitor:  [RX] [TX]  [RX] [TX]  [RX] [TX]  [RX] [TX]
```

### Implementation Details
- **Hardware Timer**: ESP32 timer (not millis()) for microsecond precision
- **Motor 1**: Timer triggers every 50ms, no offset
- **Motor 2**: Timer triggers every 50ms + 25ms initial delay
- **Monitor**: Threaded packet processing to prevent callback blocking

### Benefits
✅ **Zero packet collisions** - Time slots guarantee no overlap  
✅ **Deterministic timing** - Hardware timer eliminates drift  
✅ **Low latency** - 25ms offset << 50ms human perception threshold  
✅ **Scalable** - Can add more devices with additional time slots  

### Performance
- Transmission rate: 20Hz per motor
- Max desynchronization: 25ms
- Control loop frequency: 100Hz (monitor)
- Total bilateral delay: ~30-40ms (acceptable for haptics)
