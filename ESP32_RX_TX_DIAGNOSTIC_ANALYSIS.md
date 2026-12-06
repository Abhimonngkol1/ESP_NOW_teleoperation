# ESP32 RX/TX Diagnostic Analysis

## Overview
This document analyzes whether ESP32-side packet loss could be caused by high-rate RX commands blocking TX state transmission, and provides a diagnostic firmware to test this hypothesis.

## Background
The C test harness (`test_collision.c`) runs in three modes:
1. **RX-only**: Computer receives ESP32 state packets
2. **RX+TX (echo)**: Computer receives state and echoes them back at 500Hz
3. **RX+TX+PID (full control)**: Computer receives state, computes control torque, sends at 500Hz

**Observation**: In echo and PID modes, packet loss increases significantly, suggesting that high-rate TX from computer might cause ESP32-side issues.

## ESP32 Code Review

### Current Implementation (`simulator_motor_optimized.cpp`)

#### RX Callback (Non-Blocking)
```cpp
void OnDataRecv(const esp_now_recv_info_t * info, const uint8_t *data, int len) {
  if (len != sizeof(ComputerCommand)) {
    return;  // Wrong packet size
  }
  
  ComputerCommand cmd;
  memcpy(&cmd, data, sizeof(cmd));  // Fast memcpy
  
  if (cmd.motor_id == MOTOR_ID) {
    receivedCommand = cmd;          // Direct copy (no mutex needed)
    metrics.packets_received++;
  }
}
```
**Analysis**: 
- ✅ Extremely lightweight (<10μs)
- ✅ No blocking operations
- ✅ No memory allocation
- ✅ No Serial.print() in hot path

#### TX Loop (Non-Blocking)
```cpp
void loop() {
  unsigned long currentTime = millis();
  
  if (currentTime - lastUpdate >= UPDATE_INTERVAL_MS) {  // 20Hz = 50ms
    updateMotorDynamics(dt);
    
    packet_sequence++;
    esp_err_t result = esp_now_send(broadcastAddress, 
                                     (uint8_t*)&currentState, 
                                     sizeof(currentState));
  }
}
```
**Analysis**:
- ✅ Non-blocking timing with `millis()`
- ✅ No `delay()` calls
- ✅ Broadcast mode (no ACKs to wait for)
- ❓ But: does `esp_now_send()` block if WiFi RX queue is full?

### Potential ESP32-Side Issues

#### 1. WiFi RX Queue Overflow
When computer sends 500Hz commands:
- **RX rate**: 500 packets/sec × 32 bytes = 16 KB/s
- **ESP32 WiFi queue**: Limited size (default ~10-20 packets)
- **Risk**: If RX queue fills, ESP32 might:
  - Drop incoming packets
  - Block TX until queue drains
  - Prioritize RX over TX (WiFi driver behavior)

#### 2. ESP-NOW Internal Buffers
ESP-NOW uses internal buffers for both RX and TX:
- **TX buffer**: Holds packets waiting to be sent
- **RX buffer**: Holds packets waiting to be processed
- **Risk**: High RX rate might starve TX buffer

#### 3. WiFi Driver Arbitration
The ESP32 WiFi driver must arbitrate between:
- **RX processing**: Handling incoming packets
- **TX processing**: Sending outgoing packets
- **Beacon timing**: Maintaining WiFi connection
- **Risk**: Driver might prioritize RX over TX during heavy load

#### 4. Single-Core Arduino Loop
Arduino framework runs `loop()` on Core 1, WiFi on Core 0:
- **Core 0**: WiFi stack, ESP-NOW callbacks
- **Core 1**: `loop()`, `esp_now_send()`
- **Risk**: Core 1 might be too slow to call `esp_now_send()` fast enough if RX callbacks are flooding Core 0

## Diagnostic Firmware

### New Features in `simulator_motor_diagnostics.cpp`

1. **TX Diagnostics**
   - TX attempts vs success/failure rate
   - Missed TX deadlines (when loop iteration was too slow)
   - Max TX delay (worst-case timing jitter)

2. **RX Diagnostics**
   - RX callback invocation rate
   - Packets accepted vs ignored (motor_id filtering)
   - Max RX callback duration

3. **Loop Diagnostics**
   - Loop iteration count
   - Max loop iteration time
   - Identify if loop is getting blocked

4. **RX Rate Tracking**
   - Track RX rate per second
   - Average over 10-second window
   - Correlate RX rate with TX performance

### How to Use

#### 1. Flash Diagnostic Firmware
```bash
cd /mnt/hgfs/bilateral_teleop/esp_firmware

# Edit platformio.ini to use diagnostic firmware
# Change: +<test_struct_debug.cpp>
# To:     +<simulator_motor_diagnostics.cpp>

pio run -t upload && pio device monitor
```

#### 2. Run Test Modes

**Test A: Baseline (RX-only)**
```bash
# On computer
sudo ./test_collision rx

# On ESP32 serial monitor, after 30 seconds:
d  # Print detailed diagnostics
```
**Expected**: Low RX rate (~0 packets/sec), high TX success rate

**Test B: Echo Mode (RX+TX)**
```bash
# On computer
sudo ./test_collision rxtx

# On ESP32 serial monitor, after 30 seconds:
d  # Print detailed diagnostics
```
**Expected**: High RX rate (~500 packets/sec), check if TX success rate drops

**Test C: PID Mode (RX+TX+PID)**
```bash
# On computer
sudo ./test_collision pid

# On ESP32 serial monitor, after 30 seconds:
d  # Print detailed diagnostics
```
**Expected**: Similar to echo mode but with control torque applied

#### 3. Analyze Metrics

Look for these red flags:
- ❌ **TX success rate < 95%**: ESP-NOW send failures
- ❌ **Missed TX deadlines > 1%**: Loop is too slow
- ❌ **Max loop time > 20ms**: Loop is being blocked
- ❌ **Max RX callback time > 100μs**: RX callback is too slow
- ❌ **RX rate != expected**: Packets being dropped before callback

### Diagnostic Commands

| Command | Action |
|---------|--------|
| `d` | Print detailed diagnostics report |
| `z` | Reset all diagnostic counters |
| `w` | Apply +0.5 Nm torque |
| `s` | Apply -0.5 Nm torque |
| `x` | Stop (0 torque) |
| `r` | Reset motor state (pos=0, vel=0) |
| `i` | Print MAC address |
| `b` | Reboot ESP32 |

## Expected Results

### Hypothesis 1: WiFi RX Queue Overflow
**Symptom**: High RX rate causes TX failures
**Evidence to look for**:
- TX success rate drops when RX rate increases
- TX failures correlate with high RX rate
- No increase in missed TX deadlines (loop timing is fine)

**Solution**: Reduce RX rate on computer side, or increase ESP32 WiFi buffers

### Hypothesis 2: ESP-NOW Buffer Starvation
**Symptom**: TX buffer fills when RX rate is high
**Evidence to look for**:
- `esp_now_send()` returns `ESP_ERR_ESPNOW_NO_MEM`
- TX failures but loop timing is fine
- RX callback time is normal

**Solution**: Use ESP-IDF to configure larger ESP-NOW buffers

### Hypothesis 3: WiFi Driver Prioritizes RX
**Symptom**: Driver delays TX to process RX
**Evidence to look for**:
- Missed TX deadlines when RX rate is high
- Max loop time increases with RX rate
- TX success rate is normal but timing jitter increases

**Solution**: Reduce RX rate, or use ESP-IDF to tune WiFi driver priorities

### Hypothesis 4: Arduino Loop Too Slow
**Symptom**: Single-core loop can't keep up
**Evidence to look for**:
- Max loop time >> 20ms
- Missed TX deadlines even with normal RX rate
- Loop iterations < expected (50 Hz)

**Solution**: Move TX to separate RTOS task on Core 0, or use ESP-IDF

## Next Steps

1. **Flash diagnostic firmware** to both ESP32s
2. **Run all three test modes** (rx, rxtx, pid)
3. **Compare diagnostic outputs** for each mode
4. **Identify the bottleneck** using the hypothesis checklist
5. **Implement appropriate fix**:
   - If RX queue overflow: Reduce computer TX rate
   - If buffer starvation: Use ESP-IDF for larger buffers
   - If driver prioritization: Tune WiFi settings
   - If loop too slow: Use RTOS tasks

## Additional Optimizations (If Needed)

If diagnostics show ESP32 is the bottleneck, consider:

### Option 1: Reduce Computer TX Rate
Instead of 500Hz echo, send at 100Hz:
```c
// In test_collision.c control thread
if (iteration_count % 5 == 0) {  // Send every 5th iteration (100Hz)
    send_motor_command(...);
}
```

### Option 2: Use ESP-IDF for Buffer Control
Arduino framework limits configurability. Switch to ESP-IDF:
```c
// In sdkconfig
CONFIG_ESP_WIFI_RX_BA_WIN=16      // Increase RX buffer
CONFIG_ESP_WIFI_DYNAMIC_TX_BUFFER_NUM=32  // More TX buffers
CONFIG_ESPNOW_MAX_ENCRYPT_NUM=7   // More ESP-NOW peers
```

### Option 3: Multicore RTOS
Move TX to dedicated task on Core 0:
```cpp
void txTask(void* param) {
  while (1) {
    vTaskDelay(pdMS_TO_TICKS(20));  // 50Hz
    esp_now_send(...);
  }
}

void setup() {
  // ...
  xTaskCreatePinnedToCore(txTask, "TX", 4096, NULL, 1, NULL, 0);  // Core 0
}
```

### Option 4: Disable WiFi Power Save
Ensure WiFi is always active:
```cpp
esp_wifi_set_ps(WIFI_PS_NONE);  // Disable power save
```

## Conclusion

The ESP32 firmware appears well-optimized with non-blocking callbacks and timing. However, the WiFi driver's internal behavior under high RX load is unknown. The diagnostic firmware will reveal:
1. Whether ESP32 TX is actually failing (vs computer RX issues)
2. Whether high RX rate affects TX performance
3. Where the bottleneck is (queue, buffer, driver, or loop)

Use the diagnostic data to make informed decisions about where to optimize.

## References
- [ESP-NOW Best Practices](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html)
- [ESP32 WiFi Driver Configuration](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/wifi.html)
- [Arduino ESP32 Limitations](https://github.com/espressif/arduino-esp32/issues/)
