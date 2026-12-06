/****************************************************************************************
* ESP32 Motor Simulator with RX/TX DIAGNOSTICS
* 
* This firmware adds detailed diagnostics to understand if ESP32-side packet loss
* is caused by:
* 1. WiFi RX queue overflow (too many incoming commands)
* 2. TX blocking or failure when RX rate is high
* 3. ESP-NOW internal buffer issues
* 
* KEY METRICS TRACKED:
* - RX callback invocation rate
* - TX success/failure rate
* - Time spent in RX callback
* - TX timing jitter
* - Missed TX opportunities (if loop is blocked)
* 
* USAGE:
* 1. Flash this to ESP32
* 2. Run C test_collision in different modes (rx, rxtx, pid)
* 3. Watch serial output for diagnostic info
* 4. Type 'd' to dump detailed diagnostics
*****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_system.h>

// Simulation configuration
#define MOTOR_ID 1  // Change to 2 for second ESP32
#define WIFI_CHANNEL 1  // Must match computer's monitor interface

// Broadcast MAC for ESP-NOW (no ACKs, fastest)
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

esp_now_peer_info_t peerInfo;

// Motor state packet - 24 bytes aligned
struct MotorState {
  uint8_t motor_id;
  uint16_t seq_num;
  uint8_t padding;
  uint32_t timestamp_us;
  float position;    // radians
  float velocity;    // rad/s
  float torque;      // N⋅m
} __attribute__((packed)) currentState;

uint16_t packet_sequence = 0;

// Command from computer - MUST HAVE motor_id for filtering
struct ComputerCommand {
    uint8_t motor_id;
    uint8_t padding;
    float position;
    float velocity;
    float torque;
    float timestamp;
    float reserved;
} __attribute__((packed)) receivedCommand;

// Virtual motor dynamics
float virtual_position = 0.0f;
float virtual_velocity = 0.0f;
const float INERTIA = 0.01f;
const float DAMPING = 0.05f;
const float MAX_VELOCITY = 50.0f;

// Timing - 50Hz for stability
unsigned long lastUpdate = 0;
const unsigned long UPDATE_INTERVAL_MS = 20;  // 50Hz

//================================================================================================
// DIAGNOSTIC METRICS (New!)
//================================================================================================
struct DiagnosticMetrics {
    // TX metrics
    uint32_t tx_attempts = 0;
    uint32_t tx_success = 0;
    uint32_t tx_failures = 0;
    uint32_t tx_missed_deadlines = 0;  // Times we were late for TX
    uint32_t tx_max_delay_us = 0;      // Max time after scheduled TX
    
    // RX metrics
    uint32_t rx_callbacks = 0;          // Total RX callbacks
    uint32_t rx_packets_accepted = 0;   // Packets for this motor
    uint32_t rx_packets_ignored = 0;    // Packets for other motors
    uint32_t rx_callback_max_time_us = 0;  // Longest RX callback duration
    
    // Timing metrics
    uint32_t loop_iterations = 0;
    uint32_t loop_max_time_us = 0;      // Longest loop iteration
    unsigned long last_stats_print = 0;
    
    // RX rate tracking (for detecting high-rate commands)
    uint32_t rx_rate_samples[10] = {0}; // Last 10 seconds of RX counts
    uint8_t rx_rate_index = 0;
} diag;

//================================================================================================
// OPTIMIZED WIFI INITIALIZATION
//================================================================================================
void initOptimizedWiFi() {
  Serial.println("🚀 Starting optimized WiFi init...");
  
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  
  Serial.printf("  MAC Address: %s\n", WiFi.macAddress().c_str());
  Serial.printf("  Setting channel %d...\n", WIFI_CHANNEL);
  
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  
  Serial.println("  Setting WiFi rate to 54Mbps...");
  esp_err_t result = esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M);
  if (result != ESP_OK) {
    Serial.printf("  ⚠️  Set rate failed: 0x%x\n", result);
  } else {
    Serial.println("  ✅ WiFi rate set to 54Mbps!");
  }
  
  Serial.println("✅ Optimized WiFi ready!");
}

//================================================================================================
// ESP-NOW CALLBACKS WITH DIAGNOSTICS
//================================================================================================
void OnDataRecv(const esp_now_recv_info_t * info, const uint8_t *data, int len) {
  uint32_t callback_start = micros();
  
  diag.rx_callbacks++;
  
  if (len != sizeof(ComputerCommand)) {
    return;  // Wrong packet size
  }
  
  ComputerCommand cmd;
  memcpy(&cmd, data, sizeof(cmd));
  
  // FILTER: Only process commands for THIS motor
  if (cmd.motor_id == MOTOR_ID) {
    receivedCommand = cmd;
    diag.rx_packets_accepted++;
  } else {
    diag.rx_packets_ignored++;
  }
  
  // Track RX callback duration
  uint32_t callback_duration = micros() - callback_start;
  if (callback_duration > diag.rx_callback_max_time_us) {
    diag.rx_callback_max_time_us = callback_duration;
  }
}

void OnDataSent(const uint8_t *mac, esp_now_send_status_t status) {
  if (status == ESP_NOW_SEND_SUCCESS) {
    diag.tx_success++;
  } else {
    diag.tx_failures++;
  }
}

//================================================================================================
// MOTOR SIMULATION
//================================================================================================
void updateMotorDynamics(float dt) {
  float applied_torque = receivedCommand.torque;
  
  float accel = (applied_torque - DAMPING * virtual_velocity) / INERTIA;
  virtual_velocity += accel * dt;
  virtual_velocity = constrain(virtual_velocity, -MAX_VELOCITY, MAX_VELOCITY);
  virtual_position += virtual_velocity * dt;
  
  // Wrap position to [-π, π]
  while (virtual_position > PI) virtual_position -= 2.0f * PI;
  while (virtual_position < -PI) virtual_position += 2.0f * PI;
  
  // Update packet
  currentState.motor_id = MOTOR_ID;
  currentState.seq_num = packet_sequence;
  currentState.padding = 0;
  currentState.timestamp_us = micros();
  currentState.position = virtual_position;
  currentState.velocity = virtual_velocity;
  currentState.torque = applied_torque;
}

//================================================================================================
// DIAGNOSTIC COMMANDS
//================================================================================================
void printDetailedDiagnostics() {
  Serial.println("\n╔════════════════════════════════════════════════════════════╗");
  Serial.printf("║              ESP32 DIAGNOSTIC REPORT (Motor %d)             ║\n", MOTOR_ID);
  Serial.println("╠════════════════════════════════════════════════════════════╣");
  
  // TX Metrics
  Serial.println("║ TX METRICS:                                                ║");
  Serial.printf("║   Attempts:      %10u                             ║\n", diag.tx_attempts);
  Serial.printf("║   Success:       %10u  (%.2f%%)                  ║\n", 
                diag.tx_success, 
                100.0f * diag.tx_success / max(1u, diag.tx_attempts));
  Serial.printf("║   Failures:      %10u  (%.2f%%)                  ║\n",
                diag.tx_failures,
                100.0f * diag.tx_failures / max(1u, diag.tx_attempts));
  Serial.printf("║   Missed DL:     %10u                             ║\n", diag.tx_missed_deadlines);
  Serial.printf("║   Max TX delay:  %10u us                         ║\n", diag.tx_max_delay_us);
  Serial.println("║                                                            ║");
  
  // RX Metrics
  Serial.println("║ RX METRICS:                                                ║");
  Serial.printf("║   Callbacks:     %10u                             ║\n", diag.rx_callbacks);
  Serial.printf("║   Accepted:      %10u  (for motor %d)             ║\n", 
                diag.rx_packets_accepted, MOTOR_ID);
  Serial.printf("║   Ignored:       %10u  (other motors)            ║\n", diag.rx_packets_ignored);
  Serial.printf("║   Max CB time:   %10u us                         ║\n", diag.rx_callback_max_time_us);
  
  // Calculate RX rate (average over last 10 samples)
  uint32_t total_rx = 0;
  for (int i = 0; i < 10; i++) {
    total_rx += diag.rx_rate_samples[i];
  }
  Serial.printf("║   Avg RX rate:   %10u pkts/sec                   ║\n", total_rx / 10);
  Serial.println("║                                                            ║");
  
  // Loop Metrics
  Serial.println("║ LOOP METRICS:                                              ║");
  Serial.printf("║   Iterations:    %10u                             ║\n", diag.loop_iterations);
  Serial.printf("║   Max loop time: %10u us                         ║\n", diag.loop_max_time_us);
  Serial.println("║                                                            ║");
  
  // Motor State
  Serial.println("║ MOTOR STATE:                                               ║");
  Serial.printf("║   Position:      %10.3f rad                       ║\n", virtual_position);
  Serial.printf("║   Velocity:      %10.3f rad/s                     ║\n", virtual_velocity);
  Serial.printf("║   Torque:        %10.3f Nm                        ║\n", receivedCommand.torque);
  
  Serial.println("╚════════════════════════════════════════════════════════════╝\n");
}

void handleSerialInput() {
  if (!Serial.available()) return;
  
  char cmd = Serial.read();
  switch(cmd) {
    case 'w': receivedCommand.torque = 0.5f; Serial.println("→ +Torque"); break;
    case 's': receivedCommand.torque = -0.5f; Serial.println("→ -Torque"); break;
    case 'x': receivedCommand.torque = 0.0f; Serial.println("→ Stop"); break;
    case 'r':
      virtual_position = 0.0f;
      virtual_velocity = 0.0f;
      Serial.println("→ Reset motor state");
      break;
    case 'd':
      printDetailedDiagnostics();
      break;
    case 'z':
      // Reset diagnostic counters
      memset(&diag, 0, sizeof(diag));
      Serial.println("→ Diagnostics reset");
      break;
    case 'i':
      Serial.printf("MAC: %s\n", WiFi.macAddress().c_str());
      break;
    case 'b':
      Serial.println("Rebooting...");
      delay(100);
      ESP.restart();
      break;
  }
}

//================================================================================================
// SETUP
//================================================================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n═══════════════════════════════════════════════════════════");
  Serial.printf("  ESP32 Motor Simulator with DIAGNOSTICS (Motor #%d)\n", MOTOR_ID);
  Serial.println("═══════════════════════════════════════════════════════════");
  
  initOptimizedWiFi();
  
  Serial.println("Initializing ESP-NOW...");
  if (esp_now_init() != ESP_OK) {
    Serial.println("❌ ESP-NOW init failed!");
    return;
  }
  
  esp_now_register_recv_cb(OnDataRecv);
  esp_now_register_send_cb(OnDataSent);
  
  memset(&peerInfo, 0, sizeof(peerInfo));
  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.ifidx = WIFI_IF_STA;
  peerInfo.channel = WIFI_CHANNEL;
  peerInfo.encrypt = false;
  
  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("❌ Failed to add broadcast peer!");
    return;
  }
  
  Serial.println("✅ ESP-NOW ready!");
  Serial.printf("📡 TX rate: %dHz, channel %d\n", 
                1000 / UPDATE_INTERVAL_MS, WIFI_CHANNEL);
  Serial.println("Commands: w/s=torque, x=stop, r=reset, d=diagnostics, z=reset stats, b=reboot\n");
  
  lastUpdate = millis();
  diag.last_stats_print = millis();
}

//================================================================================================
// MAIN LOOP WITH DIAGNOSTICS
//================================================================================================
void loop() {
  uint32_t loop_start = micros();
  unsigned long currentTime = millis();
  
  diag.loop_iterations++;
  
  // Update motor at fixed rate
  if (currentTime - lastUpdate >= UPDATE_INTERVAL_MS) {
    // Check if we missed our deadline
    uint32_t delay_ms = currentTime - lastUpdate - UPDATE_INTERVAL_MS;
    if (delay_ms > 0) {
      diag.tx_missed_deadlines++;
      if (delay_ms * 1000 > diag.tx_max_delay_us) {
        diag.tx_max_delay_us = delay_ms * 1000;
      }
    }
    
    float dt = (currentTime - lastUpdate) / 1000.0f;
    lastUpdate = currentTime;
    
    // Update dynamics
    updateMotorDynamics(dt);
    
    // Send state
    packet_sequence++;
    diag.tx_attempts++;
    esp_err_t result = esp_now_send(broadcastAddress, 
                                     (uint8_t*)&currentState, 
                                     sizeof(currentState));
    
    // Note: TX success/failure is tracked in OnDataSent callback
  }
  
  // Print periodic stats (every 1 second for detailed diagnostics)
  if (currentTime - diag.last_stats_print >= 1000) {
    diag.last_stats_print = currentTime;
    
    // Store RX rate sample
    diag.rx_rate_samples[diag.rx_rate_index] = diag.rx_packets_accepted;
    diag.rx_rate_index = (diag.rx_rate_index + 1) % 10;
    
    // Reset per-second counter
    uint32_t rx_this_second = diag.rx_packets_accepted;
    
    // Quick stats line
    Serial.printf("📊 TX=%u/%u (%.1f%%) RX=%u/sec MaxCB=%uus MaxLoop=%uus\n",
                  diag.tx_success, diag.tx_attempts,
                  100.0f * diag.tx_success / max(1u, diag.tx_attempts),
                  rx_this_second,
                  diag.rx_callback_max_time_us,
                  diag.loop_max_time_us);
    
    // Reset some counters for next period (but keep cumulative stats)
    diag.rx_callback_max_time_us = 0;
    diag.loop_max_time_us = 0;
  }
  
  // Handle serial commands
  handleSerialInput();
  
  // Track loop time
  uint32_t loop_duration = micros() - loop_start;
  if (loop_duration > diag.loop_max_time_us) {
    diag.loop_max_time_us = loop_duration;
  }
}
