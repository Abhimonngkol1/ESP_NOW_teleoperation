/****************************************************************************************
* ESP32 Motor with Real Encoder - Bilateral Teleoperation
* Combines ESP-NOW communication with analog encoder reading
* 
* Hardware:
* - ESP32 (any variant)
* - MKS SERVO 5010 analog encoder on GPIO 27
* - ESP-NOW for bilateral communication
*****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_private/wifi.h>
#include <esp_system.h>

// ============================================================================
// Configuration
// ============================================================================

#define MOTOR_ID 1  // Change to 2 for second motor
#define WIFI_CHANNEL 1
#define ENCODER_PIN 32  // Analog encoder
#define UPDATE_RATE_HZ 250  // 250Hz update rate
#define UPDATE_INTERVAL_MS (1000 / UPDATE_RATE_HZ)

// Encoder calibration (from your test - using full range)
#define ADC_MIN 0
#define ADC_MAX 4095
#define NUM_ENCODER_SAMPLES 5  // Quick averaging

// Broadcast address
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
esp_now_peer_info_t peerInfo;

// ============================================================================
// Data Structures
// ============================================================================

// CRITICAL: NO __attribute__((packed))! C++ compiler adds padding:
//   Offset 0: motor_id (1 byte)
//   Offset 1: [COMPILER PADDING] (1 byte - uint16 needs 2-byte alignment)
//   Offset 2-3: seq_num (2 bytes)
//   Offset 4: padding (1 byte)
//   Offset 5-7: [COMPILER PADDING] (3 bytes - uint32 needs 4-byte alignment)
//   Offset 8-11: timestamp_us (4 bytes)
//   Offset 12-15: position (4 bytes float)
//   Offset 16-19: velocity (4 bytes float)
//   Offset 20-23: torque (4 bytes float)
//   Total: 24 bytes (matches monitor's '<BxHxxxxIfff' format)
struct MotorState {
  uint8_t motor_id;
  uint16_t seq_num;
  uint8_t padding;
  uint32_t timestamp_us;
  float position;    // radians
  float velocity;    // rad/s
  float torque;      // N⋅m (commanded)
} currentState;  // NO packed attribute!

// CRITICAL: NO __attribute__((packed))! C++ compiler adds padding:
//   Offset 0-1: motor_id, padding (2 bytes)
//   Offset 2-3: [COMPILER PADDING] (2 bytes - float needs 4-byte alignment)
//   Offset 4-7: position (4 bytes)
//   Offset 8-11: velocity (4 bytes)
//   Offset 12-15: torque (4 bytes)
//   Offset 16-19: timestamp (4 bytes)
//   Offset 20-23: reserved (4 bytes)
//   Total: 24 bytes (matches monitor's '<BBxxfffff' format)
struct ComputerCommand {
    uint8_t motor_id;
    uint8_t padding;
    float position;
    float velocity;
    float torque;
    float timestamp;
    float reserved;
} receivedCommand;  // NO packed attribute!

// ============================================================================
// Global Variables
// ============================================================================

uint16_t packet_sequence = 0;
unsigned long lastUpdate = 0;
unsigned long lastDebugPrint = 0;

// Encoder state
float current_position = 0.0f;
float current_velocity = 0.0f;
float last_position = 0.0f;
unsigned long last_encoder_time = 0;

// Metrics
struct {
    uint32_t packets_sent = 0;
    uint32_t packets_received = 0;
    uint32_t encoder_reads = 0;
    uint32_t send_failures = 0;
} metrics;

// ============================================================================
// Encoder Functions
// ============================================================================

uint16_t readEncoderFiltered() {
    uint32_t sum = 0;
    for (int i = 0; i < NUM_ENCODER_SAMPLES; i++) {
        sum += analogRead(ENCODER_PIN);
    }
    return sum / NUM_ENCODER_SAMPLES;
}

void updateEncoder() {
    unsigned long current_time = micros();
    
    // Read filtered ADC
    uint16_t raw_adc = readEncoderFiltered();
    
    // Convert to radians (0-4095 → 0-2π)
    current_position = ((float)(raw_adc - ADC_MIN) / (ADC_MAX - ADC_MIN)) * 2.0 * PI;
    
    // Calculate velocity
    if (last_encoder_time > 0) {
        float dt = (current_time - last_encoder_time) / 1000000.0f;
        float position_diff = current_position - last_position;
        
        // Handle wraparound (crossing 0/2π boundary)
        if (position_diff > PI) position_diff -= 2.0 * PI;
        if (position_diff < -PI) position_diff += 2.0 * PI;
        
        current_velocity = position_diff / dt;
    }
    
    last_position = current_position;
    last_encoder_time = current_time;
    metrics.encoder_reads++;
}

// ============================================================================
// ESP-NOW Callbacks
// ============================================================================

void OnDataRecv(const esp_now_recv_info_t * info, const uint8_t *data, int len) {
    if (len == sizeof(ComputerCommand)) {
        ComputerCommand cmd;
        memcpy(&cmd, data, sizeof(cmd));
        
        if (cmd.motor_id == MOTOR_ID) {
            receivedCommand = cmd;
            metrics.packets_received++;
        }
    }
}

void OnDataSent(const uint8_t *mac, esp_now_send_status_t status) {
    // Silent - no output to avoid slowing down loop
}

// ============================================================================
// WiFi Initialization (Simple - ESP-NOW compatible)
// ============================================================================

void initWiFi() {
    // Simple WiFi setup that works with ESP-NOW
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);
    
    // Set WiFi channel using promiscuous mode trick
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
    
    // Set WiFi data rate for ESP-NOW
    esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M);
}

// ============================================================================
// Setup
// ============================================================================

void setup() {
    Serial.begin(115200);
    delay(500);
    
    Serial.println("\n========================================");
    Serial.printf("Motor %d with Real Encoder\n", MOTOR_ID);
    Serial.println("========================================");
    
    // Configure ADC - Match working simple_motor_test config exactly!
    analogReadResolution(12);         // 12-bit (0-4095)
    analogSetAttenuation(ADC_11db);   // 0-3.3V range
    delay(100);  // Let ADC settle
    
    // CRITICAL: GPIO32 is ADC1_CH4 (WiFi safe!)
    // GPIO27 would be ADC2_CH7 (has WiFi interference)
    // ADC1 pins: 32-39 are WiFi-compatible
    
    // Test encoder multiple times
    Serial.printf("Testing encoder (GPIO%d/ADC1)... ", ENCODER_PIN);
    delay(100);
    for (int i = 0; i < 5; i++) {
        uint16_t test_read = analogRead(ENCODER_PIN);
        Serial.printf("%d ", test_read);
        delay(50);
    }
    Serial.println();
    
    uint16_t final_read = analogRead(ENCODER_PIN);
    if (final_read == 0) {
        Serial.println("❌ ERROR: Encoder reads 0!");
        Serial.printf("   Check: Signal->GPIO%d, VCC->3.3V/5V, GND->GND\n", ENCODER_PIN);
    } else if (final_read == 4095) {
        Serial.println("⚠️  WARNING: Encoder at maximum!");
    } else {
        Serial.println("✅ Encoder working");
    }
    
    // Initialize WiFi FIRST (required for ESP-NOW)
    Serial.print("\nInitializing WiFi... ");
    initWiFi();
    Serial.printf("✅ MAC: %s\n", WiFi.macAddress().c_str());
    
    // Initialize ESP-NOW (must be AFTER WiFi.mode(WIFI_STA))
    Serial.print("Initializing ESP-NOW... ");
    if (esp_now_init() != ESP_OK) {
        Serial.println("❌ FAILED!");
        Serial.println("   ESP-NOW requires WiFi in STA mode");
        return;
    }
    Serial.println("✅ OK");
    
    // Register callbacks
    esp_now_register_recv_cb(OnDataRecv);
    esp_now_register_send_cb(OnDataSent);
    
    // Test encoder AFTER WiFi/ESP-NOW to check for interference
    Serial.print("Encoder reading AFTER WiFi: ");
    for (int i = 0; i < 3; i++) {
        Serial.printf("%d ", analogRead(ENCODER_PIN));
        delay(20);
    }
    Serial.println();
    
    // Add broadcast peer
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, broadcastAddress, 6);
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.channel = WIFI_CHANNEL;
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("❌ Failed to add peer!");
        return;
    }
    
    Serial.printf("\n✅ Ready! Running at %dHz on channel %d\n", UPDATE_RATE_HZ, WIFI_CHANNEL);
    Serial.println("Commands: m=metrics, r=reset, b=reboot\n");
    
    lastUpdate = millis();
    lastDebugPrint = millis();
}

// ============================================================================
// Main Loop
// ============================================================================

void loop() {
    unsigned long currentTime = millis();
    
    // Update at fixed rate
    if (currentTime - lastUpdate >= UPDATE_INTERVAL_MS) {
        lastUpdate = currentTime;
        
        // Read encoder
        updateEncoder();
        
        // Update state packet
        currentState.motor_id = MOTOR_ID;
        currentState.seq_num = ++packet_sequence;
        currentState.padding = 0;
        currentState.timestamp_us = micros();
        currentState.position = current_position;
        currentState.velocity = current_velocity;
        currentState.torque = receivedCommand.torque;
        
        // Send via ESP-NOW
        esp_err_t result = esp_now_send(broadcastAddress, 
                                        (uint8_t*)&currentState, 
                                        sizeof(currentState));
        if (result == ESP_OK) {
            metrics.packets_sent++;
        } else {
            metrics.send_failures++;
            // Print error occasionally
            if (metrics.send_failures % 100 == 1) {
                Serial.printf("❌ Send failed: %d (total failures: %u)\n", result, metrics.send_failures);
            }
        }
    }
    
    // Debug output every 1 second (more frequent for encoder debugging)
    if (currentTime - lastDebugPrint >= 1000) {
        lastDebugPrint = currentTime;
        
        // Read current ADC for debug
        uint16_t debug_adc = analogRead(ENCODER_PIN);
        
        // Calculate success rate
        uint32_t total_attempts = metrics.packets_sent + metrics.send_failures;
        float success_rate = (total_attempts > 0) ? (metrics.packets_sent * 100.0 / total_attempts) : 0;
        
        Serial.printf("M%d | ADC: %4d | Pos: %.2f rad (%.1f°) | Vel: %.2f rad/s | Torque: %.3f | TX: %u/%u (%.1f%%) RX: %u\n",
                      MOTOR_ID,
                      debug_adc,
                      current_position,
                      current_position * 180.0 / PI,
                      current_velocity,
                      receivedCommand.torque,
                      metrics.packets_sent,
                      total_attempts,
                      success_rate,
                      metrics.packets_received);
    }
    
    // Handle serial commands
    if (Serial.available()) {
        char cmd = Serial.read();
        switch(cmd) {
            case 'm':
            case 'M':
                {
                    uint16_t current_adc = analogRead(ENCODER_PIN);
                    uint32_t total_attempts = metrics.packets_sent + metrics.send_failures;
                    float success_rate = (total_attempts > 0) ? (metrics.packets_sent * 100.0 / total_attempts) : 0;
                    
                    Serial.println("\n=== METRICS ===");
                    Serial.printf("Motor ID: %d\n", MOTOR_ID);
                    Serial.printf("Encoder Pin: GPIO%d\n", ENCODER_PIN);
                    Serial.printf("Raw ADC: %d (0-4095)\n", current_adc);
                    Serial.printf("Voltage: %.2f V\n", (current_adc * 3.3) / 4095.0);
                    Serial.printf("Position: %.3f rad (%.1f°)\n", current_position, current_position * 180.0 / PI);
                    Serial.printf("Velocity: %.3f rad/s\n", current_velocity);
                    Serial.printf("Commanded Torque: %.3f Nm\n", receivedCommand.torque);
                    Serial.printf("Packets TX: %u (%.1f%% success)\n", metrics.packets_sent, success_rate);
                    Serial.printf("Packets RX: %u\n", metrics.packets_received);
                    Serial.printf("Send Failures: %u\n", metrics.send_failures);
                    Serial.printf("Encoder reads: %u\n", metrics.encoder_reads);
                    Serial.println("===============\n");
                }
                break;
                
            case 'r':
            case 'R':
                Serial.println("Resetting metrics...");
                metrics.packets_sent = 0;
                metrics.packets_received = 0;
                metrics.encoder_reads = 0;
                metrics.send_failures = 0;
                packet_sequence = 0;
                break;
                
            case 'b':
            case 'B':
                Serial.println("Rebooting...");
                delay(100);
                ESP.restart();
                break;
        }
    }
}
