/****************************************************************************************
 * ESP32-to-ESP32 Bilateral Teleoperation Benchmark for Research Paper
 * 
 * Tests bilateral control performance at multiple control rates with:
 * - Motor dynamics simulation (same as simulator_motor.cpp)
 * - Ben Kaltz PD control (same as bilateral_teleop_full_cv1.c)
 * - Round-Trip Time (RTT) measurement
 * - Packet loss and burst loss tracking (Gilbert-Elliot model compatible)
 * - Position/velocity tracking performance
 * 
 * This script should be run on BOTH ESP32s with MOTOR_ID set to 1 and 2
 * The two motors will form a bilateral teleoperation system:
 * - Motor 1 follows Motor 2, Motor 2 follows Motor 1
 * - Control torque computed using linear impedance control
 * - Motor dynamics simulated using inertia model
 * 
 * FREQUENCY SELECTION based on:
 * - Silva & Santos (2023): "A Compensation Model for Packet Loss Using Kalman Filter
 *   in Wireless Network Control Systems" - Energies 16(8):3329
 *   → Used 350ms (2.86 Hz) sampling for IEEE 802.15.4 motor control
 * - Wireless network constraints and ESP-NOW latency characteristics
 * - Bilateral teleoperation transparency requirements (100-1000 Hz typical)
 * - Human haptic bandwidth (0-30 Hz) with Nyquist sampling considerations
 * 
 * Data is logged via Serial in CSV format for analysis
 ****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>

// Configuration - SET THIS TO 1 or 2 for each ESP32
#define MOTOR_ID 2 // Change to 2 for the second ESP32

// Test frequencies to benchmark (Hz)
// Testing range: 50 Hz to 400 Hz (limited by computer's 600 packet/sec monitoring capability)
// With 2 ESP32s, 400 Hz from each = 800 packets/sec max (margined for safety)
//
// MEASUREMENT CLARIFICATION:
// This benchmark measures ROUND-TRIP TIME (RTT), NOT inter-packet arrival time
// 
// What we measure:
// - RTT: Time from sending a packet until receiving response from remote (echo)
// - Packet loss rate: Missing sequence numbers
// - Burst losses: Consecutive packet drops
// - Position/velocity tracking errors
//
// Control loop timing per iteration:
// 1. Read remote motor state (from last received packet)
// 2. Compute control torque using PD control
// 3. Apply torque to local motor simulation
// 4. Update motor dynamics (position, velocity)
// 5. Send updated state packet with local timestamp
// Total: ~200-500 μs depending on frequency
//
// RTT Measurement:
// - We send packet with our timestamp
// - Remote ESP32 echoes it back in their packet
// - We calculate RTT = current_time - echoed_timestamp
// - This gives true round-trip communication latency
//
// JUSTIFICATION FOR FREQUENCY SELECTION:
// 1. Monitor Constraint:
//    - Computer monitoring limited to ~600 packets/sec
//    - With 2 ESP32s bidirectional: 300 Hz * 2 = 600 packets/sec
//    - Testing up to 400 Hz for safety margin
//
// 2. Wireless Communication Limits:
//    - ESP-NOW typical latency: 10-30ms round-trip
//    - IEEE 802.15.4 research (Silva 2023): 2.86 Hz baseline
//    - Modern ESP32: Can handle 500+ Hz with burst losses
//
// 3. Haptic Control Quality Tiers:
//    - 50-100 Hz: Adequate (above Nyquist for 30 Hz human perception)
//    - 100-200 Hz: Good (typical bilateral teleop)
//    - 200-400 Hz: Excellent (transparent haptics)
//    - 400+ Hz: Limited by monitoring, not ESP32 capability
//
// 4. Expected Packet Loss by Frequency:
//    - 50-100 Hz: <2% loss, rare bursts
//    - 100-250 Hz: 2-5% loss, occasional bursts
//    - 250-400 Hz: 5-10% loss, frequent bursts
//
// SELECTED FREQUENCIES (Conservative to Aggressive):
const uint16_t TEST_FREQUENCIES[] = {100, 200, 300, 400, 500};
const uint8_t NUM_FREQUENCIES = 5;

// Test duration per frequency (seconds)
// Longer duration allows better statistical significance for packet loss analysis
const uint16_t TEST_DURATION_SEC = 30;

// Motor simulation parameters (same as simulator_motor.cpp)
const float INERTIA = 0.2f;       // kg⋅m² - motor inertia
const float DAMPING = 0.1f;       // N⋅m⋅s - damping coefficient
const float MAX_VELOCITY = 2.0f;  // rad/s - safety limit

// Bilateral control gains (same as bilateral_teleop_full_cv1.c)
const float KP = 8.0f;            // Proportional gain
const float KD = 0.5f;            // Derivative gain
const float CONTROL_DAMPING = 0.1f; // Leader velocity damping
const float TORQUE_CLAMP = 2.0f;  // Maximum torque limit

// Packet structure for bidirectional testing
struct TestPacket {
    uint8_t motor_id;
    uint8_t padding;
    uint16_t seq_num;
    uint32_t timestamp_us;  // Sender's timestamp in microseconds
    uint32_t echo_timestamp_us;  // Echo of last received timestamp (for RTT)
    float position;         // radians - actual simulated position
    float velocity;         // rad/s - actual simulated velocity
    float torque;           // N⋅m - actual applied torque
} __attribute__((packed));  // Total: 28 bytes

// Virtual motor state (local simulation)
struct MotorState {
    float position;
    float velocity;
    float acceleration;
    float applied_torque;
} local_motor, remote_motor;

// Statistics tracking
struct Statistics {
    uint32_t packets_sent;
    uint32_t packets_received;
    uint32_t packets_lost;
    uint32_t last_received_seq;
    
    // Round-Trip Time (RTT) tracking (microseconds)
    uint32_t rtt_sum;
    uint32_t rtt_count;
    uint32_t rtt_min;
    uint32_t rtt_max;
    
    // Burst loss tracking
    uint32_t burst_loss_2;   // 2 consecutive packets lost
    uint32_t burst_loss_3;   // 3 consecutive packets lost
    uint32_t burst_loss_4;   // 4 consecutive packets lost
    uint32_t burst_loss_5plus; // 5+ consecutive packets lost
    
    uint16_t current_burst_count;
    bool in_burst;
    
    // Tracking performance metrics
    float pos_error_sum;
    float vel_error_sum;
    uint32_t tracking_samples;
} stats;

// RTT buffer (store last 1000 values for distribution analysis)
const uint16_t RTT_BUFFER_SIZE = 1000;
uint32_t rtt_buffer[RTT_BUFFER_SIZE];
uint16_t rtt_buffer_index = 0;

// Last received timestamp from remote (for echoing back)
uint32_t last_remote_timestamp = 0;

// Broadcast address
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
esp_now_peer_info_t peerInfo;

// Test state
uint16_t current_test_freq = 0;
uint8_t current_test_index = 0;
uint16_t local_seq_num = 0;
bool test_running = false;
unsigned long test_start_time = 0;

// Angle difference with wrapping (same as bilateral_teleop_full_cv1.c)
float angle_diff(float a, float b) {
    float diff = a - b;
    while (diff > PI) diff -= 2.0f * PI;
    while (diff < -PI) diff += 2.0f * PI;
    return diff;
}

// Linear impedance control (same as bilateral_teleop_full_cv1.c)
float linear_impedance_control(float leader_pos, float leader_vel,
                                float follower_pos, float follower_vel) {
    // Position and velocity errors
    float pos_error = angle_diff(leader_pos, follower_pos);
    float vel_error = leader_vel - follower_vel;
    
    // Linear impedance control law
    float torque = (KP * pos_error) + (KD * vel_error) - (CONTROL_DAMPING * leader_vel);
    
    // Torque clamping (safety)
    if (torque > TORQUE_CLAMP) torque = TORQUE_CLAMP;
    if (torque < -TORQUE_CLAMP) torque = -TORQUE_CLAMP;
    
    return torque;
}

// Update motor dynamics (same as simulator_motor.cpp)
void updateMotorDynamics(MotorState *motor, float dt) {
    // Pure inertial dynamics: a = T / I - damping
    motor->acceleration = (motor->applied_torque - DAMPING * motor->velocity) / INERTIA;
    
    // Update velocity: v = v + a*dt
    motor->velocity += motor->acceleration * dt;
    
    // Safety velocity limit
    motor->velocity = constrain(motor->velocity, -MAX_VELOCITY, MAX_VELOCITY);
    
    // Update position: p = p + v*dt
    motor->position += motor->velocity * dt;
    
    // Wrap position at 2π
    while (motor->position >= 2.0f * PI) motor->position -= 2.0f * PI;
    while (motor->position < 0.0f) motor->position += 2.0f * PI;
}

// Receive callback
void OnDataRecv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (len != sizeof(TestPacket)) return;
    
    TestPacket received_pkt;
    memcpy(&received_pkt, data, sizeof(TestPacket));
    
    // Only process packets from the OTHER motor
    if (received_pkt.motor_id == MOTOR_ID) return;
    
    // Update remote motor state from received packet
    remote_motor.position = received_pkt.position;
    remote_motor.velocity = received_pkt.velocity;
    remote_motor.applied_torque = received_pkt.torque;
    
    // Store remote's timestamp for echoing back
    last_remote_timestamp = received_pkt.timestamp_us;
    
    // Calculate RTT if remote echoed our timestamp back
    uint32_t now = micros();
    if (received_pkt.echo_timestamp_us > 0) {
        uint32_t rtt = now - received_pkt.echo_timestamp_us;
        
        // Sanity check: RTT should be reasonable (< 1 second)
        if (rtt < 1000000) {
            stats.rtt_sum += rtt;
            stats.rtt_count++;
            
            if (stats.rtt_count == 1 || rtt < stats.rtt_min) {
                stats.rtt_min = rtt;
            }
            if (stats.rtt_count == 1 || rtt > stats.rtt_max) {
                stats.rtt_max = rtt;
            }
            
            // Store in circular buffer for distribution analysis
            rtt_buffer[rtt_buffer_index] = rtt;
            rtt_buffer_index = (rtt_buffer_index + 1) % RTT_BUFFER_SIZE;
        }
    }
    
    // Detect packet loss and burst loss
    stats.packets_received++;
    
    if (stats.packets_received > 1) {
        uint16_t expected_seq = stats.last_received_seq + 1;
        
        if (received_pkt.seq_num != expected_seq) {
            // Packet loss detected - calculate gap with wrap-around handling
            uint16_t gap;
            if (received_pkt.seq_num > expected_seq) {
                gap = received_pkt.seq_num - expected_seq;
            } else {
                // Wrap-around case: seq_num wrapped from 65535 to 0
                gap = (65536 - expected_seq) + received_pkt.seq_num;
            }
            stats.packets_lost += gap;  // Track total packets lost from remote motor
            
            // Classify burst loss
            if (gap >= 5) {
                stats.burst_loss_5plus++;
            } else if (gap == 4) {
                stats.burst_loss_4++;
            } else if (gap == 3) {
                stats.burst_loss_3++;
            } else if (gap == 2) {
                stats.burst_loss_2++;
            }
        }
    }
    
    stats.last_received_seq = received_pkt.seq_num;
}

void initStatistics() {
    memset(&stats, 0, sizeof(stats));
    stats.rtt_min = 0xFFFFFFFF;  // Max uint32
    local_seq_num = 0;
    rtt_buffer_index = 0;
    last_remote_timestamp = 0;
    
    // Reset motor states
    memset(&local_motor, 0, sizeof(local_motor));
    memset(&remote_motor, 0, sizeof(remote_motor));
}

void printTestHeader() {
    Serial.println("\n========================================");
    Serial.println("ESP32-to-ESP32 Communication Benchmark");
    Serial.println("========================================");
    Serial.printf("Motor ID: %d\n", MOTOR_ID);
    Serial.printf("MAC Address: %s\n", WiFi.macAddress().c_str());
    Serial.println("Test Frequencies: 50, 100, 200, 300, 400 Hz");
    Serial.printf("Test Duration: %d seconds per frequency\n", TEST_DURATION_SEC);
    Serial.println("\nMEASUREMENTS:");
    Serial.println("- Round-Trip Time (RTT)");
    Serial.println("- Packet loss rate and burst patterns");
    Serial.println("- Position/velocity tracking errors");
    Serial.println("NOTE: This measures true RTT (send → receive response)!");
    Serial.println("========================================\n");
    Serial.println("Waiting for user to start test...");
    Serial.println("Press 's' to start benchmark");
}

void printTestResults(uint16_t freq) {
    Serial.println("\n========================================");
    Serial.printf("RESULTS: %d Hz Test\n", freq);
    Serial.println("========================================");
    
    // CSV Header (print at first test of each benchmark run)
    if (current_test_index == 0) {
        Serial.println("\n--- CSV DATA START ---");
        Serial.println("motor_id,frequency_hz,duration_sec,packets_sent,packets_received,packets_lost,loss_rate_percent,rtt_min_us,rtt_avg_us,rtt_max_us,rtt_std_us,rtt_jitter_us,pos_error_avg_rad,vel_error_avg_rads,burst_2,burst_3,burst_4,burst_5plus");
    }
    
    // Calculate statistics
    // Note: packets_lost already calculated in OnDataRecv from sequence gaps
    float loss_rate = (stats.packets_sent > 0) 
        ? (stats.packets_lost * 100.0f / stats.packets_sent) 
        : 0.0f;
    
    float rtt_avg = (stats.rtt_count > 0) 
        ? (stats.rtt_sum / (float)stats.rtt_count) 
        : 0.0f;
    
    // Calculate RTT standard deviation (jitter)
    float rtt_variance = 0.0f;
    if (stats.rtt_count > 1) {
        for (uint16_t i = 0; i < min(rtt_buffer_index, RTT_BUFFER_SIZE); i++) {
            float diff = rtt_buffer[i] - rtt_avg;
            rtt_variance += diff * diff;
        }
        rtt_variance /= (stats.rtt_count - 1);
    }
    float rtt_std = sqrt(rtt_variance);
    
    // Calculate tracking performance
    float pos_error_avg = (stats.tracking_samples > 0) 
        ? (stats.pos_error_sum / stats.tracking_samples) 
        : 0.0f;
    float vel_error_avg = (stats.tracking_samples > 0)
        ? (stats.vel_error_sum / stats.tracking_samples)
        : 0.0f;
    
    // Print CSV line
    Serial.printf("%d,%d,%d,%lu,%lu,%lu,%.2f,%lu,%.1f,%lu,%.1f,%.1f,%.4f,%.4f,%lu,%lu,%lu,%lu\n",
                  MOTOR_ID,
                  freq,
                  TEST_DURATION_SEC,
                  stats.packets_sent,
                  stats.packets_received,
                  stats.packets_lost,
                  loss_rate,
                  stats.rtt_min,
                  rtt_avg,
                  stats.rtt_max,
                  rtt_std,
                  rtt_std,  // Jitter = standard deviation of RTT
                  pos_error_avg,
                  vel_error_avg,
                  stats.burst_loss_2,
                  stats.burst_loss_3,
                  stats.burst_loss_4,
                  stats.burst_loss_5plus);
    
    // Print RTT distribution samples (for violin plot)
    Serial.printf("\n--- RTT DISTRIBUTION %dHz (samples) ---\n", freq);
    uint16_t samples_to_print = min(rtt_buffer_index, RTT_BUFFER_SIZE);
    Serial.printf("rtt_samples_%dHz:", freq);
    for (uint16_t i = 0; i < samples_to_print; i++) {
        Serial.printf("%lu", rtt_buffer[i]);
        if (i < samples_to_print - 1) Serial.print(",");
    }
    Serial.println("\n");
}

void startTest(uint8_t test_index) {
    current_test_index = test_index;
    current_test_freq = TEST_FREQUENCIES[test_index];
    test_running = true;
    test_start_time = millis();
    
    initStatistics();
    
    Serial.printf("\n[TEST %d/%d] Starting %d Hz test...\n", 
                  test_index + 1, NUM_FREQUENCIES, current_test_freq);
}

void stopTest() {
    test_running = false;
    printTestResults(current_test_freq);
    
    // Move to next frequency
    if (current_test_index < NUM_FREQUENCIES - 1) {
        delay(2000);  // 2 second gap between tests
        startTest(current_test_index + 1);
    } else {
        Serial.println("\n========================================");
        Serial.println("ALL TESTS COMPLETED!");
        Serial.println("--- CSV DATA END ---");
        Serial.println("========================================");
        Serial.println("\nCopy the CSV data between START and END markers");
        Serial.println("Press 's' to restart benchmark");
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    // Initialize WiFi
    WiFi.mode(WIFI_STA);
    
    // Initialize ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW init failed!");
        return;
    }
    
    // Set WiFi channel
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
    
    // Set data rate
    esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M);
    
    // Register receive callback
    esp_now_register_recv_cb(OnDataRecv);
    
    // Add broadcast peer
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, broadcastAddress, 6);
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.channel = 1;
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("Failed to add peer!");
        return;
    }
    
    printTestHeader();
}

void loop() {
    // Check for user input to start test
    if (Serial.available()) {
        char cmd = Serial.read();
        if (cmd == 's' || cmd == 'S') {
            if (!test_running) {
                startTest(0);  // Start first test
            }
        }
    }
    
    if (!test_running) {
        delay(100);
        return;
    }
    
    // Check if test duration elapsed
    unsigned long elapsed = millis() - test_start_time;
    if (elapsed >= TEST_DURATION_SEC * 1000) {
        stopTest();
        return;
    }
    
    // Control loop at target frequency
    static unsigned long last_control = 0;
    unsigned long interval_us = 1000000 / current_test_freq;
    unsigned long now = micros();
    
    if (now - last_control >= interval_us) {
        last_control = now;
        float dt = interval_us / 1000000.0f;  // Convert to seconds
        
        // Bilateral teleoperation control (Ben Kaltz PD control)
        // Local motor follows remote motor, remote motor follows local motor
        float control_torque = linear_impedance_control(
            remote_motor.position, remote_motor.velocity,  // Leader (remote)
            local_motor.position, local_motor.velocity     // Follower (local)
        );
        
        // Apply control torque to local motor
        local_motor.applied_torque = control_torque;
        
        // Update local motor dynamics
        updateMotorDynamics(&local_motor, dt);
        
        // Track position and velocity errors (for performance analysis)
        float pos_error = abs(angle_diff(local_motor.position, remote_motor.position));
        float vel_error = abs(local_motor.velocity - remote_motor.velocity);
        stats.pos_error_sum += pos_error;
        stats.vel_error_sum += vel_error;
        stats.tracking_samples++;
        
        // Prepare packet with actual simulated motor state
        TestPacket pkt;
        pkt.motor_id = MOTOR_ID;
        pkt.padding = 0;
        pkt.seq_num = local_seq_num++;
        pkt.timestamp_us = micros();
        pkt.echo_timestamp_us = last_remote_timestamp;  // Echo remote's timestamp
        pkt.position = local_motor.position;
        pkt.velocity = local_motor.velocity;
        pkt.torque = local_motor.applied_torque;
        
        // Send packet
        esp_err_t result = esp_now_send(broadcastAddress, 
                                        (uint8_t*)&pkt, 
                                        sizeof(pkt));
        
        if (result == ESP_OK) {
            stats.packets_sent++;
        }
        
        // Progress indicator every second
        if (elapsed % 1000 < 50) {
            Serial.printf("[%d Hz] Progress: %lu/%d sec | Sent: %lu | RX: %lu | Lost: %lu | Pos: %.2f | Vel: %.2f\n",
                          current_test_freq,
                          elapsed / 1000,
                          TEST_DURATION_SEC,
                          stats.packets_sent,
                          stats.packets_received,
                          stats.packets_lost,
                          local_motor.position,
                          local_motor.velocity);
        }
    }
}
