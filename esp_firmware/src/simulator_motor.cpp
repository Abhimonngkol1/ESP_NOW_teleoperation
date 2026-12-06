/****************************************************************************************
* ESP32 Motor Simulator - Simulates two virtual motors for bilateral teleoperation testing
* This simulates motor dynamics, delays, and packet loss
*****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_system.h>

// Simulation configuration
#define MOTOR_ID 1  // Change to 2 for second ESP32, 3 for third ESP32 simulator
#define SIMULATE_DELAY_MS 0  // Network delay simulation
#define PACKET_LOSS_PERCENT 0  // Simulate 5% packet loss

// ESP-NOW BROADCAST mode - send to all devices (no specific MAC needed)
// Computer will identify packets by MAC address
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};  // Broadcast MAC

esp_now_peer_info_t peerInfo;

// Motor state - NOW WITH SEQUENCE NUMBER and TIMESTAMP for latency measurement
struct MotorState {
  uint8_t motor_id;
  uint16_t seq_num;       // Sequence number (0-65535, wraps around)
  uint8_t padding;        // Padding byte
  uint32_t timestamp_us;  // ESP32 timestamp in microseconds (for ESP32-to-ESP32 latency)
  float position;         // radians
  float velocity;         // rad/s
  float torque;           // N⋅m
} currentState;  // Total: 1+2+1+4+4+4+4 = 20 bytes

// Sequence number counter
uint16_t packet_sequence = 0;

// Command from computer - NOW WITH MOTOR_ID for filtering broadcasts!
struct ComputerCommand {
    uint8_t motor_id;       // Which motor this command is for (1, 2, 3, etc.)
    uint8_t padding;        // Alignment padding
    float position;
    float velocity;
    float torque;
    float timestamp;        // Computer timestamp for RTT
    float reserved;         // Reserved for future use
} receivedCommand;  // Total: 1+1+5*4 = 22 bytes (24 with padding)

// Virtual motor parameters - PURE INERTIAL MODEL (no friction/damping)
float virtual_position = 0.0f;
float virtual_velocity = 0.0f;
float virtual_acceleration = 0.0f;
const float INERTIA = 0.2f;       // kg⋅m² (20x higher - much slower acceleration)
const float DAMPING = 0.1f;       // Higher damping for slower, controlled movement
const float MAX_VELOCITY = 2.0f;  // Max velocity 2 rad/s = 115 deg/s

// Timing
unsigned long lastUpdate = 0;
const unsigned long UPDATE_INTERVAL_US = 2000;  // 500Hz update rate (2000 microseconds)
const unsigned long TDMA_OFFSET_US = 0;      // Motor 1 sends first (no offset)
unsigned long lastSendMicros = 0;            // Track last send time in microseconds

// Metrics tracking  
struct Metrics {
  uint32_t packets_sent = 0;
  uint32_t packets_received = 0;
  uint32_t packets_lost = 0;
  uint32_t total_delay_us = 0;
  uint32_t delay_samples = 0;
  uint32_t packets_received_last_sec = 0; // New: packets received in the current second
  uint32_t packets_received_per_sec = 0;  // New: packets received in the last full second
  char last_sender_mac[18] = "N/A";
  ComputerCommand last_received_cmd = {};
} metrics;

// Forward declaration
void printMetrics();

// Callback for receiving commands
void OnDataRecv(const esp_now_recv_info_t * esp_now_info, const uint8_t *incomingData, int len) {
  if (len == sizeof(ComputerCommand)) {
    ComputerCommand cmd;
    memcpy(&cmd, incomingData, sizeof(cmd));
    
    // FILTER: Only process commands meant for THIS motor
    if (cmd.motor_id == MOTOR_ID) {
      receivedCommand = cmd;
      metrics.packets_received++;
      metrics.packets_received_last_sec++; // Increment per-second counter
      // Store last sender MAC address and command for summary print
      if (esp_now_info && esp_now_info->src_addr) {
        snprintf(metrics.last_sender_mac, sizeof(metrics.last_sender_mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                 esp_now_info->src_addr[0], esp_now_info->src_addr[1], esp_now_info->src_addr[2],
                 esp_now_info->src_addr[3], esp_now_info->src_addr[4], esp_now_info->src_addr[5]);
      } else {
        strcpy(metrics.last_sender_mac, "??:??:??:??:??:??");
      }
      metrics.last_received_cmd = cmd;
    } else {
      // Ignore commands for other motors
    }
  }
}

// Simulate packet loss
bool shouldDropPacket() {
  return (random(100) < PACKET_LOSS_PERCENT);
}

// Virtual motor dynamics simulation - PURE INERTIAL (no friction)
void updateMotorDynamics(float dt) {
  float applied_torque = receivedCommand.torque;
  
  // Pure inertial dynamics: a = T / I (Newton's 2nd law, no damping)
  // Torque directly causes angular acceleration, velocity keeps increasing
  virtual_acceleration = (applied_torque - DAMPING * virtual_velocity) / INERTIA;
  
  // Update velocity: v = v + a*dt
  virtual_velocity += virtual_acceleration * dt;
  
  // Safety velocity limit
  virtual_velocity = constrain(virtual_velocity, -MAX_VELOCITY, MAX_VELOCITY);
  
  // Update position: p = p + v*dt
  virtual_position += virtual_velocity * dt;
  
  // Wrap position at 2π (one full rotation: 0 → 6.28 → 0)
  // This allows smooth rotation without jumping at ±π
  while (virtual_position >= 2.0f * PI) virtual_position -= 2.0f * PI;
  while (virtual_position < 0.0f) virtual_position += 2.0f * PI;
  
  // Update current state
  currentState.motor_id = MOTOR_ID;
  currentState.seq_num = packet_sequence;  // Set sequence number
  currentState.padding = 0;
  currentState.timestamp_us = micros();  // ESP32 timestamp for latency measurement
  currentState.position = virtual_position;
  currentState.velocity = virtual_velocity;
  currentState.torque = applied_torque;
}

// Add user input for manual motor control (optional)
void handleUserInput() {
  if (Serial.available()) {
    char cmd = Serial.read();
    switch(cmd) {
      case 'w': // Apply positive torque
        receivedCommand.torque = 0.1f;
        Serial.println("Manual: Positive torque");
        break;
      case 's': // Apply negative torque
        receivedCommand.torque = -0.1f;
        Serial.println("Manual: Negative torque");
        break;
      case 'x': // Stop
        receivedCommand.torque = 0.0f;
        Serial.println("Manual: Stop");
        break;
      case 'r': // Reset position
        virtual_position = 0.0f;
        virtual_velocity = 0.0f;
        Serial.println("Manual: Reset");
        break;
      case 'm': // Print metrics
        printMetrics();
        break;
      case 'i': // Print MAC address
        Serial.printf("ESP32 MAC Address: %s\n", WiFi.macAddress().c_str());
        break;
      case 'b': // Reboot ESP32
      case 'B':
        Serial.println("Rebooting ESP32...");
        delay(500);
        ESP.restart();
        break;
    }
  }
}

void printMetrics() {
  Serial.println("\n=== METRICS ===");
  Serial.printf("Motor ID: %d\n", MOTOR_ID);
  Serial.printf("Packets Sent: %u\n", metrics.packets_sent);
  Serial.printf("Packets Received: %u\n", metrics.packets_received);
  Serial.printf("Estimated Packet Loss: %u (%.1f%%)\n", 
                metrics.packets_lost,
                (metrics.packets_lost * 100.0f) / max((uint32_t)1, metrics.packets_sent));
  
  if (metrics.delay_samples > 0) {
    Serial.printf("Average Delay: %u us\n", 
                  metrics.total_delay_us / metrics.delay_samples);
  }
  
  Serial.printf("Current State - Pos: %.3f rad, Vel: %.3f rad/s, Torque: %.3f Nm\n",
                currentState.position, currentState.velocity, currentState.torque);
  Serial.println("===============\n");
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\n=== Motor Simulator %d Starting ===\n", MOTOR_ID);
  
  // Set device as Wi-Fi Station
  WiFi.mode(WIFI_STA);
  Serial.printf("MAC Address: %s\n", WiFi.macAddress().c_str());

  // Init ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
    return;
  }

  // Set WiFi channel to 1
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  Serial.println("WiFi channel set to 6");

  // Set WiFi data rate
  esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M);

  // Register receive callback (accepts broadcasts from computer)
  esp_now_register_recv_cb(OnDataRecv);

  // Add broadcast address as peer for sending packets
  memset(&peerInfo, 0, sizeof(peerInfo));  // Zero-initialize struct
  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.ifidx = WIFI_IF_STA;     // Specify WiFi interface
  peerInfo.channel = 6;             // Set to channel 6 to match WiFi adapter
  peerInfo.encrypt = false;
  
  Serial.printf("Adding broadcast peer (FF:FF:FF:FF:FF:FF) on channel %d\n", peerInfo.channel);
  
  esp_err_t addStatus = esp_now_add_peer(&peerInfo);
  if (addStatus != ESP_OK) {
    Serial.printf("Failed to add broadcast peer! Error: 0x%x\n", addStatus);
    return;
  }
  Serial.println("Broadcast peer added successfully!");

  // Initialize state
  currentState.motor_id = MOTOR_ID;
  currentState.position = 0.0f;
  currentState.velocity = 0.0f;
  currentState.torque = 0.0f;
  
  receivedCommand.torque = 0.0f;
  receivedCommand.position = 0.0f;
  receivedCommand.velocity = 0.0f;
  
  lastUpdate = millis();
  
  Serial.println("Simulator ready!");
  Serial.printf("Motor ID: %d, TDMA offset: %lu us\n", MOTOR_ID, TDMA_OFFSET_US);
  Serial.println("Commands: w=forward, s=backward, x=stop, r=reset, m=metrics");
  
  // Apply TDMA offset before starting loop (Motor 1 has 0 offset)
  if (TDMA_OFFSET_US > 0) {
    delayMicroseconds(TDMA_OFFSET_US);
  }
}

void loop() {
  unsigned long currentTime = micros();
  
  // Update motor dynamics at fixed rate
  if (currentTime - lastUpdate >= UPDATE_INTERVAL_US) {
    float dt = (currentTime - lastUpdate) / 1000000.0f; // Convert to seconds
    lastUpdate = currentTime;
    
    // Update virtual motor
    updateMotorDynamics(dt);
    
    // Simulate network delay
    delay(SIMULATE_DELAY_MS);
    
    // Send motor state to computer (with simulated packet loss)
    if (!shouldDropPacket()) {
      uint32_t sendTime = micros();
      
      // TDMA: Ensure minimum time gap from last transmission to prevent collision
      if (lastSendMicros > 0) {
        unsigned long timeSinceLastSend = sendTime - lastSendMicros;
        if (timeSinceLastSend < TDMA_OFFSET_US) {
          delayMicroseconds(TDMA_OFFSET_US - timeSinceLastSend);
          sendTime = micros();
        }
      }
      lastSendMicros = sendTime;
      
      // Increment sequence number before sending
      packet_sequence++;
      currentState.seq_num = packet_sequence;
      
      // Send to broadcast address (all devices on channel will receive)
      esp_err_t result = esp_now_send(broadcastAddress, 
                                      (uint8_t *) &currentState, 
                                      sizeof(currentState));
      
      if (result == ESP_OK) {
        metrics.packets_sent++;
        uint32_t latency = micros() - sendTime;
        metrics.total_delay_us += latency;
        metrics.delay_samples++;
      } else {
        // Serial.printf("Send failed! Error: 0x%x\n", result);
      }
    } else {
      metrics.packets_lost++;
      packet_sequence++;  // Increment even on dropped packets to simulate loss
      Serial.println("Packet dropped (simulated loss)");
    }
    
    // Print state every second
    static unsigned long lastPrint = 0;
    if (currentTime - lastPrint >= 1000000) { // 1 second in microseconds
      lastPrint = currentTime;
      metrics.packets_received_per_sec = metrics.packets_received_last_sec;
      metrics.packets_received_last_sec = 0;
      Serial.printf("M%d State - Seq: %u, Pos: %.3f, Vel: %.3f, Torque: %.3f | RX/sec: %u\n",
                    MOTOR_ID, packet_sequence, currentState.position, 
                    currentState.velocity, currentState.torque,
                    metrics.packets_received_per_sec);
      // Print last received command and MAC address
      Serial.printf("Last RX from %s: Torque: %.3f, Target Pos: %.3f, Target Vel: %.3f, Timestamp: %.3f\n",
                    metrics.last_sender_mac,
                    metrics.last_received_cmd.torque,
                    metrics.last_received_cmd.position,
                    metrics.last_received_cmd.velocity,
                    metrics.last_received_cmd.timestamp);
    }
  }
  
  // Handle manual input
  handleUserInput();
}
