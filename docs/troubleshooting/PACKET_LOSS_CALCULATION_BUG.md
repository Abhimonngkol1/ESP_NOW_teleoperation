# 📊 Packet Loss Calculation - Detailed Explanation

## 🎯 How Packet Loss is Calculated

### Algorithm Overview

The code tracks **consecutive sequence numbers** to detect gaps (lost packets).

```c
// For each received packet:
1. Extract LOW byte of seq_num (the byte that increments)
2. Calculate expected LOW byte = (last LOW byte + 1) mod 256
3. Compare current LOW byte vs expected
4. If different → packets were lost
5. Count how many: diff = current - expected (with wraparound)
```

---

## 📋 Step-by-Step Example

### Scenario 1: No Packet Loss (Perfect Reception)
```
Packet  seq_num   LOW byte  Expected  Diff  Lost?
------  --------  --------  --------  ----  -----
  1     0xC501    0x01      -         -     INIT
  2     0xC502    0x02      0x02      0     ✅ OK
  3     0xC503    0x03      0x03      0     ✅ OK
  4     0xC504    0x04      0x04      0     ✅ OK
  5     0xC505    0x05      0x05      0     ✅ OK

Total packets lost: 0
```

### Scenario 2: One Packet Lost
```
Packet  seq_num   LOW byte  Expected  Diff  Lost?
------  --------  --------  --------  ----  -----
  1     0xC501    0x01      -         -     INIT
  2     0xC502    0x02      0x02      0     ✅ OK
  3     0xC503    0x03      0x03      0     ✅ OK
  (4)   0xC504    0x04      -         -     ❌ LOST (never received)
  5     0xC505    0x05      0x04      1     🔴 GAP! (expected 0x04, got 0x05)

Calculation:
  expected_low = 0x04
  current_low  = 0x05
  diff = 0x05 - 0x04 = 1 packet lost

Total packets lost: 1
```

### Scenario 3: Multiple Packets Lost in a Row
```
Packet  seq_num   LOW byte  Expected  Diff  Lost?
------  --------  --------  --------  ----  -----
  1     0xC501    0x01      -         -     INIT
  2     0xC502    0x02      0x02      0     ✅ OK
  3     0xC503    0x03      0x03      0     ✅ OK
  (4)   0xC504    0x04      -         -     ❌ LOST
  (5)   0xC505    0x05      -         -     ❌ LOST
  (6)   0xC506    0x06      -         -     ❌ LOST
  7     0xC507    0x07      0x04      3     🔴 GAP! (expected 0x04, got 0x07)

Calculation:
  expected_low = 0x04
  current_low  = 0x07
  diff = 0x07 - 0x04 = 3 packets lost

Total packets lost: 3
```

### Scenario 4: Wraparound with No Loss
```
Packet  seq_num   LOW byte  Expected  Diff  Lost?
------  --------  --------  --------  ----  -----
254     0xC5FE    0xFE      0xFE      0     ✅ OK
255     0xC5FF    0xFF      0xFF      0     ✅ OK
256     0xC500    0x00      0x00      0     ✅ OK (wraparound normal)
257     0xC501    0x01      0x01      0     ✅ OK

Calculation at wraparound (packet 256):
  expected_low = (0xFF + 1) & 0xFF = 0x00 ✅
  current_low  = 0x00
  diff = 0 (no loss)

Total packets lost: 0
```

### Scenario 5: Wraparound WITH Loss
```
Packet  seq_num   LOW byte  Expected  Diff  Lost?
------  --------  --------  --------  ----  -----
254     0xC5FE    0xFE      0xFE      0     ✅ OK
255     0xC5FF    0xFF      0xFF      0     ✅ OK
(256)   0xC500    0x00      -         -     ❌ LOST
(257)   0xC501    0x01      -         -     ❌ LOST
258     0xC502    0x02      0x00      2     🔴 GAP! (expected 0x00, got 0x02)

Calculation at packet 258:
  last_low     = 0xFF (from packet 255)
  expected_low = 0x00 (wraparound)
  current_low  = 0x02
  diff = 0x02 - 0x00 = 2 packets lost

Total packets lost: 2
```

---

## 🔢 The Math Behind It

### Normal Case (no wraparound):
```c
if (current_low > expected_low) {
    diff = current_low - expected_low;
}

Example:
  expected = 0x04, current = 0x07
  diff = 0x07 - 0x04 = 3 packets lost ✅
```

### Wraparound Case:
```c
else {
    // When current < expected, it must have wrapped
    diff = (256 - expected_low) + current_low;
}

Example:
  expected = 0xFF, current = 0x02
  
  Packets from 0xFF to 0xFF: none (we're past 0xFF)
  Packets from 0x00 to 0x02: 0x00, 0x01, 0x02 (but 0x02 was received)
  
  Lost: 0x00, 0x01 → 2 packets
  
  Calculation:
  diff = (256 - 0xFF) + 0x02 
       = 1 + 2 
       = 3
  
  Wait, that's wrong! Let me recalculate...
  
  Actually:
  From 0xFF to 0x02:
    0xFF → 0x00 (wrap)
    0x00 → 0x01
    0x01 → 0x02 (received)
  
  Expected 0x00, got 0x02 → missed 0x00 and 0x01 → 2 lost
  
  Formula: diff = (256 - expected) + current
         = (256 - 255) + 2  (using decimal)
         = 1 + 2 = 3
  
  ❌ This is WRONG! It counts one extra!
```

---

## 🐛 **FOUND THE BUG!**

The wraparound calculation is **WRONG**! Let me trace through it:

### Example: expected=0xFF (255), current=0x02 (2)

**What we expect to see:**
- Packet 255 (0xFF) ← last received
- Packet 256 (0x00) ← EXPECTED next, but lost
- Packet 257 (0x01) ← lost  
- Packet 258 (0x02) ← RECEIVED

**Packets lost: 2** (packets 256 and 257, or 0x00 and 0x01)

**Current formula:**
```c
diff = (256 - expected_low) + current_low
     = (256 - 255) + 2
     = 1 + 2
     = 3  ❌ WRONG! Should be 2!
```

**Correct formula:**
```c
// When wrapping, we need:
// - Packets from (last + 1) to 0xFF
// - Plus packets from 0x00 to (current - 1)
// Total = (255 - last) + current

// Simpler: just count the gap modulo 256
diff = (current_low - expected_low) & 0xFF
     = (2 - 0) & 0xFF  // expected was incremented to 0x00 already
     = 2 ✅ CORRECT!

// OR even simpler:
diff = (current_low + 256 - expected_low) % 256
```

---

## 🔧 The Fix

### Current (WRONG) Code:
```c
if (current_seq_low > expected_seq_low) {
    diff = current_seq_low - expected_seq_low;
} else {
    // Wraparound case
    diff = (256 - expected_seq_low) + current_seq_low;  ❌
}
```

### Corrected Code:
```c
// Much simpler - works for both cases!
diff = (current_seq_low + 256 - expected_seq_low) % 256;

// If diff == 0, no loss
// If diff > 0, that's how many packets lost
```

### Alternative (explicit):
```c
int16_t diff_signed = (int16_t)current_seq_low - (int16_t)expected_seq_low;
if (diff_signed < 0) {
    diff_signed += 256;  // Handle wraparound
}
uint8_t diff = (uint8_t)diff_signed;
```

---

## 📊 Test Cases for the Fix

```c
Test 1: Normal case
  expected = 0x04, current = 0x07
  diff = (0x07 + 256 - 0x04) % 256 = 259 % 256 = 3 ✅

Test 2: No loss
  expected = 0x05, current = 0x05
  diff = (0x05 + 256 - 0x05) % 256 = 256 % 256 = 0 ✅

Test 3: Wraparound, 2 lost
  expected = 0x00 (after 0xFF), current = 0x02
  diff = (0x02 + 256 - 0x00) % 256 = 258 % 256 = 2 ✅

Test 4: Wraparound, no loss
  expected = 0x00 (after 0xFF), current = 0x00
  diff = (0x00 + 256 - 0x00) % 256 = 256 % 256 = 0 ✅

Test 5: Large wraparound gap
  expected = 0xFE (254), current = 0x05 (5)
  Packets lost: 0xFF, 0x00, 0x01, 0x02, 0x03, 0x04 = 6 packets
  diff = (0x05 + 256 - 0xFE) % 256 = (5 + 256 - 254) % 256 = 7 % 256 = 7
  ❌ Wait, should be 6! Let me recount...
  
  From 0xFE to 0x05:
    0xFE (254) ← last received
    0xFF (255) ← expected, lost
    0x00 (0)   ← lost
    0x01 (1)   ← lost
    0x02 (2)   ← lost
    0x03 (3)   ← lost
    0x04 (4)   ← lost
    0x05 (5)   ← received
  
  Expected after 0xFE is 0xFF
  diff = (0x05 + 256 - 0xFF) % 256 = (5 + 256 - 255) % 256 = 6 ✅
```

---

## ✅ Summary

Your packet loss count is **unrealistic** because of the **wraparound formula bug**:

```c
// WRONG (adds 1 extra):
diff = (256 - expected_low) + current_low;

// CORRECT:
diff = (current_low + 256 - expected_low) % 256;
```

This bug causes the counter to add **1 extra lost packet** every time there's a wraparound!

If ESP32 wraps 100 times during your test, that's **100 false packets** added to the loss count!

**Let me fix this now!** 🔧
