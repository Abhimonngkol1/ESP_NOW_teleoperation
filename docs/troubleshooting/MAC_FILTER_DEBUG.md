# MAC Filtering Debug Analysis

## Problem
You're seeing unexpectedly high "own TX" packet counts (~24,000 packets filtered as "own TX" vs ~7,000 routed to motors). This suggests that:

1. **WiFi monitor mode echo**: The WiFi adapter in monitor mode is capturing packets transmitted by the PC itself (this is normal behavior)
2. **Possible MAC address extraction bug**: The early MAC filtering might be extracting the wrong MAC address field
3. **Retransmissions**: WiFi might be retransmitting packets, causing duplicates
4. **Other WiFi traffic**: The BPF filter might not be tight enough, allowing non-ESP-NOW packets through

## Current Code Flow

```
Raw packet received → Stage 1 (count all)
    ↓
Packet too small? → Drop (stage_too_small++)
    ↓
Extract MAC from radiotap_len + 10
    ↓
MAC == PC_WIFI_MAC? → Drop (stage_own_packet++)
    ↓
Parse ESP-NOW packet → Stage 2 (stage2_parsed_ok++ or stage_parse_fail++)
    ↓
Route by MAC → Stage 3 (stage3_routed_ok++ or stage_route_fail++)
```

## Diagnostic Strategy

### 1. Verify MAC Address Extraction
The `extract_mac()` function extracts the source MAC at `radiotap_len + 10`:
- `radiotap_len + 0-1`: Frame Control
- `radiotap_len + 2-3`: Duration
- `radiotap_len + 4-9`: Address 1 (Destination)
- `radiotap_len + 10-15`: Address 2 (Source) ← **We extract this**
- `radiotap_len + 16-21`: Address 3 (BSSID)

This should be correct for ESP-NOW packets.

### 2. Check for WiFi Echo
In monitor mode, the PC's WiFi adapter will capture:
- **Packets it transmits** (our commands to ESP32s) - Should match PC_WIFI_MAC
- **Packets it receives** (telemetry from ESP32s) - Should match MOTOR1_MAC or MOTOR2_MAC
- **Other WiFi traffic** (beacon frames, management frames, nearby devices)

The BPF filter should eliminate most non-ESP-NOW traffic, but might let some through.

### 3. Possible Root Causes

#### a) WiFi Retransmissions
WiFi at the MAC layer can retransmit packets if ACKs are not received. If the ESP32s are not in range or have weak signal:
- Each telemetry packet might be transmitted 2-3 times
- This would inflate the "own TX" count

**Solution**: Check WiFi signal strength and retry counts in radiotap header

#### b) Bidirectional Traffic Inflation
- ESP32s send telemetry at ~500 Hz each = ~1000 packets/sec
- PC sends commands at ~500 Hz each = ~1000 packets/sec
- Total expected: ~2000 packets/sec

If you're seeing 24,000 "own TX" in 30 seconds:
- 24,000 / 30 = 800 packets/sec classified as "own TX"
- This matches the expected command rate (2 motors × 500 Hz = 1000 Hz)

**Conclusion**: The "own TX" count is probably CORRECT! It's just that the PC transmits as many commands as it receives telemetry.

#### c) MAC Address Mismatch
If PC_WIFI_MAC is incorrectly configured:
```c
static uint8_t PC_WIFI_MAC[6] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};
```

**Verify this matches your actual WiFi adapter MAC!**

Run:
```bash
ip link show wlp1s0
```

Look for the MAC address (e.g., `link/ether 1c:bf:ce:58:2e:b1`)

### 4. Expected Packet Counts

Assuming 30 seconds of operation at 500 Hz:

| Stage | Expected Count | Your Count | Status |
|-------|---------------|------------|--------|
| Stage 1 (Raw) | ~60,000 | ~70,000 | ✅ Close (includes WiFi overhead) |
| Too Small | ~0 | ~0 | ✅ Good |
| Own TX | ~30,000 | ~24,000 | ✅ **CORRECT!** (PC transmits commands) |
| Stage 2 (Parsed) | ~30,000 | ~32,000 | ✅ Good (ESP32 telemetry) |
| Stage 3 (Routed) | ~30,000 | ~7,000 | ❌ **PROBLEM!** Only 22% routed |

**The real issue is Stage 3 routing, not the "own TX" count!**

## Root Cause: Routing Failure

Out of 32,000 parsed packets:
- Only 7,000 routed to motors (22%)
- 25,000 packets **dropped at routing stage** (78%)

This means:
1. Packets are parsing correctly (Stage 2 success)
2. But MAC addresses don't match MOTOR1_MAC or MOTOR2_MAC

**Possible causes:**
- Incorrect MAC addresses in code
- ESP32s are sending packets from different MAC addresses than expected
- MAC address extraction in `parse_espnow_data()` is different from early filter

## Action Items

### 1. Verify PC WiFi MAC Address
```bash
ip link show wlp1s0 | grep "link/ether"
```

Update this line if needed:
```c
static uint8_t PC_WIFI_MAC[6] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};
```

### 2. Verify ESP32 MAC Addresses
Check the actual MAC addresses being received. Add this debug code to print the first 10 unknown MACs:

```c
if (!routed) {
    pthread_mutex_lock(&stats_mutex);
    uint64_t unknown_count = ++stats.packets_unknown_motor;
    stats.stage_route_fail++;
    pthread_mutex_unlock(&stats_mutex);
    
    // Print warning for first 10 unknown MACs
    if (unknown_count <= 10) {
        printf("[RX] ⚠️  Unknown MAC: ");
        print_mac(src_mac);
        printf(" (motor_id=%d, seq=%u)\n", state.motor_id, state.seq_num);
    }
}
```

This will show you the actual MAC addresses that are being received but not routed.

### 3. Add MAC Extraction Verification
Check if the early filter MAC matches the parsed MAC:

```c
// After parse_espnow_data() succeeds:
if (!mac_equals(quick_src_mac, src_mac)) {
    printf("[RX] ⚠️  MAC MISMATCH!\n");
    printf("  Early filter MAC: ");
    print_mac(quick_src_mac);
    printf("\n  Parsed MAC:       ");
    print_mac(src_mac);
    printf("\n");
}
```

## Conclusion

The high "own TX" count is **NORMAL** - it's just the PC's command packets being echoed back in monitor mode.

The **real problem** is that 78% of parsed packets are not being routed to motors, which means the MAC addresses in the code don't match the actual ESP32 MAC addresses.

**Next step**: Run the program and capture the "Unknown MAC" debug output to see what MAC addresses are actually being received.
