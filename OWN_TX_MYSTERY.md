# Own TX Mystery - 2.5× Multiplier Investigation

## The Mystery

You discovered a critical anomaly:

```
Commands sent:       26,700 packets (360 pkt/s)
"Own TX" filtered:   66,121 packets (893 pkt/s)
Multiplier:          2.5× more than we're sending!
```

**Your question**: "Are we dropping REAL ESP32 data packets by mistake?"

## Evidence

### Socket Statistics (Finally Working!)
```
tp_packets:  106,111 (total passed to BPF)
tp_drops:     1,218 (1.1% kernel drops)
recvfrom():  104,476 packets received
```

**Kernel drops**: 1,218 / 106,111 = 1.1% (minor, not the main issue)

### Packet Flow
```
Total received:      104,476 packets
├─ Own TX filtered:   66,121 (63.3%)  ← TOO HIGH!
├─ Motor packets:     38,355 (36.7%)
└─ Parse failures:         3 (0.0%)
```

### Key Insight
```
Expected TX rate:  360 pkt/s (commands to both motors)
Observed "own TX": 893 pkt/s (2.5× higher!)
```

## What Could Cause 2.5× Multiplier?

### Theory 1: WiFi Retransmissions ❌ (Unlikely)
- ESP-NOW uses **broadcast** (FF:FF:FF:FF:FF:FF)
- Broadcast doesn't use ACKs
- No automatic retransmissions in broadcast mode
- **Verdict**: Not the cause

### Theory 2: Driver Echo ✅ (Possible)
Some WiFi drivers echo transmitted packets back through the RX path:
- You send 1 packet
- Driver also feeds it to RX
- You see 2 copies (1 real TX, 1 echo)
- **Could explain 2× multiplier**, but not 2.5×

### Theory 3: WiFi Management Frames ✅ (Likely)
Your PC also transmits:
- Beacons
- Probe requests
- Authentication frames
- Association frames
- Keep-alive packets

These ALL have your PC's MAC as source address!

### Theory 4: Misidentified ESP32 Packets ⚠️ (YOUR CONCERN!)
**This is the scary one**: What if we're filtering REAL ESP32 data as "own TX"?

How could this happen?
- MAC extraction bug (extracting wrong address)
- Address confusion (Addr1 vs Addr2 vs Addr3)
- Packet corruption

## What The New Debug Will Show

Run the program and look for:
```
[OWN TX #1] len=200, Type=0/13 (ESP-NOW Action Frame) ✅
           Src: 1C:BF:CE:58:2E:B1 → Dst: A8:42:E3:CA:2D:E4 (Motor 1 ✅)

[OWN TX #2] len=200, Type=0/13 (ESP-NOW Action Frame) ✅
           Src: 1C:BF:CE:58:2E:B1 → Dst: 08:D1:F9:26:64:2C (Motor 2 ✅)

[OWN TX #3] len=50, Type=0/8 (Management) ⚠️ NOT ESP-NOW!
           Src: 1C:BF:CE:58:2E:B1 → Dst: FF:FF:FF:FF:FF:FF

[OWN TX SUMMARY] First 20 packets: ESP-NOW=15, Other=5
If 'Other' is high, you're seeing WiFi management frames or driver echo!
```

### What To Look For

**GOOD (Expected)**:
```
ESP-NOW=18, Other=2
Most filtered packets are ESP-NOW commands ✅
```

**BAD (Problem)**:
```
ESP-NOW=5, Other=15
Most filtered packets are NOT ESP-NOW! ⚠️
Likely management frames or driver echo
```

**CRITICAL (BUG)**:
```
[OWN TX #X] ... Dst: A8:42:E3:CA:2D:E4
But we're receiving FROM this MAC!
→ MAC extraction is broken! 🔴
```

## Expected Breakdown

### Normal System
```
Total "own TX": 360 pkt/s
├─ ESP-NOW commands:      360 pkt/s (100%) ✅
└─ Management frames:       0 pkt/s
```

### Your System (2.5× multiplier)
```
Total "own TX": 893 pkt/s
├─ ESP-NOW commands:      360 pkt/s (40%)
├─ Driver echo (ESP-NOW): 360 pkt/s (40%)  ← Duplicate!
└─ Management frames:     173 pkt/s (20%)  ← Extra!
```

OR (worst case):
```
Total "own TX": 893 pkt/s
├─ ESP-NOW commands:      360 pkt/s (40%)
├─ Misidentified ESP32:   400 pkt/s (45%)  ← BUG! 🔴
└─ Management frames:     133 pkt/s (15%)
```

## Test Procedure

```bash
# 1. Compile
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation
gcc -o bilateral_teleop_full_cv1 bilateral_teleop_full_cv1.c -O3 -Wall -Wextra -lm -lpthread

# 2. Run for 30 seconds
sudo ./bilateral_teleop_full_cv1 wlp1s0

# 3. Look at the debug output (first 20 packets)
# Count:
# - How many are "ESP-NOW Action Frame" ✅
# - How many are "Management" / "Control" / "Data" ⚠️
# - Are any destinations NOT Motor 1 or Motor 2?

# 4. Press Ctrl+C and check the summary
```

## Diagnosis Decision Tree

### Scenario A: ESP-NOW=18-20, Other=0-2 ✅
**Diagnosis**: Driver echo or retransmissions
- You're seeing your own commands multiple times
- Not filtering ESP32 packets by mistake
- **Action**: This is annoying but harmless (just wastes CPU)

### Scenario B: ESP-NOW=10-12, Other=8-10 ⚠️
**Diagnosis**: Management frames
- WiFi is chatty (beacons, probe requests, etc.)
- Not filtering ESP32 packets
- **Action**: Consider using BPF to filter management frames

### Scenario C: ESP-NOW=5-8, Other=12-15 🔴
**Diagnosis**: Severe management frame spam
- WiFi dongle is very chatty
- Wasting a lot of CPU on filtering
- **Action**: Add BPF filter for frame type

### Scenario D: See ESP32 MAC in "Dst" field 🚨
**Diagnosis**: MAC EXTRACTION BUG!
- You're extracting Source MAC from wrong position
- Filtering ESP32→PC packets as "own TX"
- **This is THE bug** - explains packet loss
- **Action**: Fix `extract_mac()` function

## How To Verify No ESP32 Packets Filtered

Check the debug output for:
```
Dst: A8:42:E3:CA:2D:E4  ← Motor 1 MAC
Dst: 08:D1:F9:26:64:2C  ← Motor 2 MAC
```

**These should ONLY appear when Src = your PC MAC!**

If you see:
```
[OWN TX #X] Src: 1C:BF:CE:58:2E:B1 → Dst: 1C:BF:CE:58:2E:B1
```
This is echo (TX looped back).

If you see:
```
[OWN TX #X] Src: 1C:BF:CE:58:2E:B1 → Dst: FF:FF:FF:FF:FF:FF
```
This is broadcast (management or your commands).

## Expected Results

### If Driver Echo (Most Likely)
```
[OWN TX SUMMARY] First 20 packets: ESP-NOW=20, Other=0
All "own TX" packets are ESP-NOW commands ✅
2.5× multiplier = each command seen ~2-3 times
```

**Explanation**: Driver echoes TX packets, or WiFi retransmits without ACK (rare for broadcast).

**Solution**: Not fixable in software, but harmless (just filters correctly).

### If Management Frames
```
[OWN TX SUMMARY] First 20 packets: ESP-NOW=12, Other=8
Seeing WiFi management frames from your PC
```

**Explanation**: Your PC is chatty on WiFi (beacons, probes, etc.).

**Solution**: Add BPF filter to only accept action frames (subtype=13).

### If MAC Extraction Bug (Your Fear)
```
[OWN TX #5] Type=0/13 (ESP-NOW)
Dst: A8:42:E3:CA:2D:E4
But this is MOTOR1_MAC - we should be RECEIVING from this!
```

**Explanation**: `extract_mac()` is reading wrong address field.

**Solution**: Fix MAC extraction to read correct address.

## Next Steps

1. **Run the program** and check the debug output
2. **Count ESP-NOW vs Other** in first 20 packets
3. **Check destination MACs** - should always be Motor1 or Motor2 when Src = PC
4. **Report back** what you see

Then we'll know exactly what's causing the 2.5× multiplier!

---

**Files Modified:**
- `bilateral_teleop_full_cv1.c` - Added detailed own TX packet analysis

**Status:** ⏳ Waiting for test results to determine root cause

**Your suspicion is valid** - we need to verify we're not accidentally filtering ESP32 packets!
