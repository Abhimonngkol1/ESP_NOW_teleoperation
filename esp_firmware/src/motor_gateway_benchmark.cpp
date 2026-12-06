/****************************************************************************************
 * ESP32 Motor Gateway Benchmark
 * Gateway Architecture Testing for Bilateral Teleoperation
 * 
 * Purpose: Test gateway architecture where PC handles control (PD + Kalman)
 *          ESP32 only simulates motor dynamics and sends/receives packets
 * 
 * Test Frequencies: 250, 500, 750, 1000, 1250, 1500 Hz
 * Test Duration: 30 seconds per frequency
 * 
 * Packet Flow:
 * 1. ESP32 sends MotorState at test frequency
 * 2. Gateway forwards to PC
 * 3. PC computes control (PD + Kalman)
 * 4. Gateway forwards MotorCommand back to ESP32
 * 5. ESP32 applies torque and updates motor dynamics
 * 
 * Metrics: Same as communication_benchmark (packet loss, latency, jitter, burst loss)
 ****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <math.h>

// Configuration
#define MOTOR_ID 1  // Change to 2 for the second ESP32

// Gateway MAC address (broadcast - gateway will receive and forward)
uint8_t gatewayAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// Test frequencies (Hz)
const uint16_t TEST_FREQUENCIES[] = {250, 500, 750, 1000, 1250, 1500};
const uint8_t NUM_FREQUENCIES = 6;
const uint16_t TEST_DURATION_SEC = 30;

// Motor simulation parameters
const float INERTIA = 0.2f;
const float DAMPING = 0.1f;
const float MAX_VELOCITY = 2.0f;

// Packet structures (24 bytes each)
struct __attribute__((packed)) MotorState {
    uint8_t motor_id;
    uint8_t padding;
    uint16_t seq_num;
    uint8_t padding2[4];
    uint32_t timestamp_us;
    float position;
    float velocity;
    float torque;
};

// Command packet received from PC (via gateway)
struct __attribute__((packed)) MotorCommand {
    uint8_t motor_id;
    uint8_t padding1;
    uint16_t seq_num;    // Sequence number from gateway
    float position;      // Not used in this benchmark
    float velocity;      // Not used in this benchmark
    float torque;        // Applied torque from PC
    float timestamp;
    float reserved;
};  // Total: 24 bytes

// Motor simulation state
struct MotorSim {
    float position = 0.0f;
    float velocity = 0.0f;
    float applied_torque = 0.0f;
};

// Remote motor state (received via gateway for tracking error)
struct RemoteMotor {
    float position = 0.0f;
    float velocity = 0.0f;
    uint32_t last_update = 0;
    bool has_data = false;
};

// Statistics structure (matching direct ESP32 benchmark)
#define ARRIVAL_BUFFER_SIZE 2000
struct Statistics {
    uint32_t packets_sent = 0;
    uint32_t packets_received = 0;
    uint32_t packets_lost = 0;
    
    // Arrival interval tracking (command arrival from PC via gateway)
    uint32_t arrival_interval_sum = 0;
    uint32_t arrival_interval_min = 0xFFFFFFFF;
    uint32_t arrival_interval_max = 0;
    uint32_t arrival_interval_count = 0;
    uint32_t last_arrival_time = 0;
    
    // Burst loss tracking (from sequence numbers in received commands)
    uint32_t burst_loss_2 = 0;
    uint32_t burst_loss_3 = 0;
    uint32_t burst_loss_4 = 0;
    uint32_t burst_loss_5plus = 0;
    uint16_t last_received_seq = 0;
    
    // Tracking performance
    float pos_error_sum = 0.0f;
    float vel_error_sum = 0.0f;
    uint32_t tracking_samples = 0;
};

// Global state
MotorSim motor;
RemoteMotor remote_motor;
uint16_t seq_num = 0;
Statistics stats;
esp_now_peer_info_t peerInfo;

// Arrival interval buffer for distribution
uint32_t arrival_interval_buffer[ARRIVAL_BUFFER_SIZE];
uint16_t arrival_buffer_index = 0;

// Test control
bool test_running = false;
uint8_t current_test_index = 0;
uint16_t current_test_freq = 0;
unsigned long test_start_time = 0;

// Update motor dynamics
void updateMotorDynamics(MotorSim* m, float dt) {
    // acceleration = (torque - damping * velocity) / inertia
    float acceleration = (m->applied_torque - DAMPING * m->velocity) / INERTIA;
    
    // Update velocity and position
    m->velocity += acceleration * dt;
    
    // Clamp velocity
    if (m->velocity > MAX_VELOCITY) m->velocity = MAX_VELOCITY;
    if (m->velocity < -MAX_VELOCITY) m->velocity = -MAX_VELOCITY;
    
    m->position += m->velocity * dt;
    
    // Wrap position to [-π, π]
    while (m->position > PI) m->position -= 2 * PI;
    while (m->position < -PI) m->position += 2 * PI;
}

// ESP-NOW receive callback - receives BOTH commands and remote motor states
void OnDataRecv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (!test_running) return;
    
    // Check if this is a command (from PC via gateway)
    if (len == sizeof(MotorCommand)) {
        MotorCommand cmd;
        memcpy(&cmd, data, sizeof(cmd));
        
        // Only process commands for this motor
        if (cmd.motor_id != MOTOR_ID) return;
        
        // Apply received torque
        motor.applied_torque = cmd.torque;
        stats.packets_received++;
        
        // Detect burst loss from sequence numbers (same as communication benchmark)
        if (stats.packets_received > 1) {
            uint16_t expected_seq = stats.last_received_seq + 1;
            if (cmd.seq_num != expected_seq) {
                // Calculate gap with wrap-around handling
                uint16_t gap;
                if (cmd.seq_num > expected_seq) {
                    gap = cmd.seq_num - expected_seq;
                } else {
                    // Wrap-around case: seq_num wrapped from 65535 to 0
                    gap = (65536 - expected_seq) + cmd.seq_num;
                }
                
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
        stats.last_received_seq = cmd.seq_num;
        
        // Calculate arrival interval (COMMAND arrival = full round-trip latency)
        uint32_t now = micros();
        if (stats.last_arrival_time > 0) {
            uint32_t interval = now - stats.last_arrival_time;
            
            // Sanity check: interval should be reasonable (< 1 second)
            if (interval < 1000000) {
                // Store interval in buffer for distribution
                if (arrival_buffer_index < ARRIVAL_BUFFER_SIZE) {
                    arrival_interval_buffer[arrival_buffer_index++] = interval;
                }
                
                stats.arrival_interval_sum += interval;
                stats.arrival_interval_count++;
                
                if (interval < stats.arrival_interval_min) stats.arrival_interval_min = interval;
                if (interval > stats.arrival_interval_max) stats.arrival_interval_max = interval;
            }
        }
        stats.last_arrival_time = now;
    }
    // Check if this is a remote motor state (forwarded by gateway)
    else if (len == sizeof(MotorState)) {
        MotorState remote_state;
        memcpy(&remote_state, data, sizeof(remote_state));
        
        // Only process state from OTHER motor
        if (remote_state.motor_id != MOTOR_ID) {
            remote_motor.position = remote_state.position;
            remote_motor.velocity = remote_state.velocity;
            remote_motor.last_update = micros();
            remote_motor.has_data = true;
            
            // Calculate tracking error
            float pos_err = motor.position - remote_motor.position;
            while (pos_err > PI) pos_err -= 2*PI;
            while (pos_err < -PI) pos_err += 2*PI;
            
            stats.pos_error_sum += fabs(pos_err);
            stats.vel_error_sum += fabs(motor.velocity - remote_motor.velocity);
            stats.tracking_samples++;
        }
    }
}

// ESP-NOW send callback
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    // Don't print anything to avoid clogging serial
}

void initStatistics() {
    seq_num = 0;
    memset(&stats, 0, sizeof(stats));
    stats.arrival_interval_min = 0xFFFFFFFF;
    arrival_buffer_index = 0;
    motor.position = 0.0f;
    motor.velocity = 0.0f;
    motor.applied_torque = 0.0f;
    remote_motor.position = 0.0f;
    remote_motor.velocity = 0.0f;
    remote_motor.last_update = 0;
    remote_motor.has_data = false;
}

void printTestHeader() {
    Serial.println("\n========================================");
    Serial.println("Gateway Benchmark - Motor Node");
    Serial.println("========================================");
    Serial.printf("Motor ID: %d\n", MOTOR_ID);
    Serial.printf("MAC Address: %s\n", WiFi.macAddress().c_str());
    Serial.println("Test Frequencies: 250, 500, 750, 1000, 1250, 1500 Hz");
    Serial.printf("Test Duration: %d seconds per frequency\n", TEST_DURATION_SEC);
    Serial.println("========================================\n");
    Serial.println("⚠️ This motor does NOT compute control!");
    Serial.println("⚠️ PC computes bilateral control with Kalman via gateway");
    Serial.println("⚠️ Benchmarks COMMAND arrival (full round-trip latency)\n");
    Serial.println("Waiting for user to start test...");
    Serial.println("Press 's' to start benchmark");
}

void printTestResults(uint16_t freq) {
    Serial.println("\n========================================");
    Serial.printf("RESULTS: %d Hz Test\n", freq);
    Serial.println("========================================");
    
    // CSV Header (print at first test)
    if (current_test_index == 0) {
        Serial.println("\n--- CSV DATA START ---");
        Serial.println("motor_id,frequency_hz,duration_sec,packets_sent,packets_received,packets_lost,loss_rate_percent,arrival_min_us,arrival_avg_us,arrival_max_us,arrival_std_us,jitter_us,pos_error_avg_rad,vel_error_avg_rads,burst_2,burst_3,burst_4,burst_5plus");
    }
    
    // Calculate packet loss (IDENTICAL to communication_benchmark)
    stats.packets_lost = stats.packets_sent - stats.packets_received;
    float loss_rate = (stats.packets_sent > 0) 
        ? (stats.packets_lost * 100.0f / stats.packets_sent) 
        : 0.0f;
    
    float arrival_avg = (stats.arrival_interval_count > 0) 
        ? (stats.arrival_interval_sum / (float)stats.arrival_interval_count) 
        : 0.0f;
    
    // Calculate jitter (std dev of arrival intervals)
    float arrival_variance = 0.0f;
    if (stats.arrival_interval_count > 1) {
        for (uint16_t i = 0; i < min(arrival_buffer_index, (uint16_t)ARRIVAL_BUFFER_SIZE); i++) {
            float diff = arrival_interval_buffer[i] - arrival_avg;
            arrival_variance += diff * diff;
        }
        arrival_variance /= (stats.arrival_interval_count - 1);
    }
    float arrival_std = sqrt(arrival_variance);
    
    // Tracking performance (calculated from remote motor state)
    float pos_error_avg = (stats.tracking_samples > 0) 
        ? (stats.pos_error_sum / stats.tracking_samples) 
        : 0.0f;
    float vel_error_avg = (stats.tracking_samples > 0) 
        ? (stats.vel_error_sum / stats.tracking_samples) 
        : 0.0f;
    
    // Burst losses already tracked in OnDataRecv via sequence numbers
    
    // Print CSV line
    Serial.printf("%d,%d,%d,%lu,%lu,%lu,%.2f,%lu,%.1f,%lu,%.1f,%.1f,%.4f,%.4f,%lu,%lu,%lu,%lu\n",
                  MOTOR_ID,
                  freq,
                  TEST_DURATION_SEC,
                  stats.packets_sent,
                  stats.packets_received,
                  stats.packets_lost,
                  loss_rate,
                  stats.arrival_interval_min,
                  arrival_avg,
                  stats.arrival_interval_max,
                  arrival_std,
                  arrival_std,  // Jitter = std dev
                  pos_error_avg,
                  vel_error_avg,
                  stats.burst_loss_2,
                  stats.burst_loss_3,
                  stats.burst_loss_4,
                  stats.burst_loss_5plus);
    
    // Print arrival interval distribution
    Serial.printf("\n--- ARRIVAL INTERVAL DISTRIBUTION %dHz (samples) ---\n", freq);
    uint16_t samples_to_print = min(arrival_buffer_index, (uint16_t)ARRIVAL_BUFFER_SIZE);
    Serial.printf("arrival_samples_%dHz:", freq);
    for (uint16_t i = 0; i < samples_to_print; i++) {
        Serial.printf("%lu", arrival_interval_buffer[i]);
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
    
    // Set data rate (suppress deprecation warning for now)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M);
    #pragma GCC diagnostic pop
    
    // Register callbacks
    esp_now_register_recv_cb(OnDataRecv);
    esp_now_register_send_cb(OnDataSent);
    
    // Add gateway as peer (broadcast for simplicity)
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, gatewayAddress, 6);
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.channel = 1;
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("Failed to add gateway peer!");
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
    
    // Calculate dt for this control cycle
    float dt = 1.0f / current_test_freq;
    
    // Update motor dynamics with received torque
    updateMotorDynamics(&motor, dt);
    
    // Prepare and send motor state
    MotorState state;
    state.motor_id = MOTOR_ID;
    state.padding = 0;
    state.seq_num = seq_num++;
    memset(state.padding2, 0, sizeof(state.padding2));
    state.timestamp_us = micros();
    state.position = motor.position;
    state.velocity = motor.velocity;
    state.torque = motor.applied_torque;
    
    // Send via ESP-NOW
    esp_err_t result = esp_now_send(gatewayAddress, (uint8_t*)&state, sizeof(state));
    
    if (result == ESP_OK) {
        stats.packets_sent++;
    }
    
    // Print progress every second (same format as communication benchmark)
    static unsigned long last_progress = 0;
    if (millis() - last_progress >= 1000) {
        unsigned long elapsed_sec = elapsed / 1000;
        Serial.printf("[%d Hz] %lu/%d sec | Sent: %u | RX: %u\n",
                     current_test_freq, elapsed_sec, TEST_DURATION_SEC,
                     stats.packets_sent, stats.packets_received);
        last_progress = millis();
    }
    
    // Delay for control frequency
    delayMicroseconds((uint32_t)(dt * 1000000));
}
