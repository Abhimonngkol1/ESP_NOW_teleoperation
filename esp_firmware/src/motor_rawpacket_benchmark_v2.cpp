/****************************************************************************************
 * ESP32 Motor Raw Packet Benchmark V2
 * Raw WiFi Packet Detection Architecture Testing
 * 
 * Purpose: Test PC with WiFi dongle in monitor mode receiving ESP-NOW packets
 *          PC runs control (PD + Kalman) and sends raw packets back
 * 
 * Test Frequencies: 100, 200, 300, 400, 500 Hz
 * Test Duration: 30 seconds per frequency
 * 
 * Architecture:
 * ESP32 → Raw WiFi Packets → PC Monitor Mode Dongle → PC Control → Raw Packets → ESP32
 * 
 * FIXED: 20-byte packet structure matching PC bilateral_teleop code
 ****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <math.h>

// Configuration
#define MOTOR_ID 1  // Change to 2 for the second ESP32

// Broadcast address (PC will receive via monitor mode)
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// Test frequencies (Hz) - Must match menu options!
const uint16_t TEST_FREQUENCIES[] = {100, 200, 300, 400, 500};
const uint8_t NUM_FREQUENCIES = 5;
const uint16_t TEST_DURATION_SEC = 30;

// Motor simulation parameters
const float INERTIA = 0.2f;
const float DAMPING = 0.1f;
const float MAX_VELOCITY = 2.0f;

// Packet structures (20 bytes each) - MATCHES PC bilateral_teleop code!
struct __attribute__((packed)) MotorState {
    uint8_t motor_id;      // Offset 0 (1 byte)
    uint16_t seq_num;      // Offset 1-2 (2 bytes)
    uint8_t padding;       // Offset 3 (1 byte)
    uint32_t timestamp_us; // Offset 4-7 (4 bytes)
    float position;        // Offset 8-11 (4 bytes)
    float velocity;        // Offset 12-15 (4 bytes)
    float torque;          // Offset 16-19 (4 bytes)
};  // Total: 20 bytes

// Command packet received from PC (via raw WiFi) - IDENTICAL to MotorState!
struct __attribute__((packed)) MotorCommand {
    uint8_t motor_id;      // Offset 0 (1 byte)
    uint16_t seq_num;      // Offset 1-2 (2 bytes)
    uint8_t padding;       // Offset 3 (1 byte)
    uint32_t timestamp_us; // Offset 4-7 (4 bytes)
    float position;        // Offset 8-11 (4 bytes)
    float velocity;        // Offset 12-15 (4 bytes)
    float torque;          // Offset 16-19 (4 bytes)
};  // Total: 20 bytes (MATCHES PC V2)

// Motor simulation state
struct MotorSim {
    float position;
    float velocity;
    float applied_torque;
};

// Remote motor state (received via PC for tracking error)
struct RemoteMotor {
    float position;
    float velocity;
    uint32_t last_update;
    bool has_data;
};

// Statistics structure (matching communication benchmark)
#define ARRIVAL_BUFFER_SIZE 2000
#define RTT_BUFFER_SIZE 2000
struct Statistics {
    uint32_t packets_sent;
    uint32_t packets_received;
    uint32_t packets_lost;
    
    // Arrival interval tracking (command arrival from PC)
    uint32_t arrival_interval_sum;
    uint32_t arrival_interval_min;
    uint32_t arrival_interval_max;
    uint32_t arrival_interval_count;
    uint32_t last_arrival_time;
    
    // RTT tracking (round-trip time)
    uint32_t rtt_sum_us;
    uint32_t rtt_min_us;
    uint32_t rtt_max_us;
    uint32_t rtt_count;
    
    // Burst loss tracking (from timing comparison)
    uint32_t burst_loss_1;         // Number of 1-packet losses
    uint32_t burst_loss_2;         // Number of 2-packet losses
    uint32_t burst_loss_3;         // Number of 3-packet losses
    uint32_t burst_loss_4;         // Number of 4-packet losses
    uint32_t burst_loss_5plus;     // Number of 5+ packet losses
    uint32_t total_lost_from_timing; // Sum of all lost packets from timing analysis
    uint16_t last_received_seq;
    
    // Tracking performance
    float pos_error_sum;
    float vel_error_sum;
    uint32_t tracking_samples;
};

// Global state
MotorSim motor = {0.0f, 0.0f, 0.0f};
RemoteMotor remote_motor = {0.0f, 0.0f, 0, false};
uint16_t seq_num = 0;
Statistics stats;
esp_now_peer_info_t peerInfo;

// Arrival interval buffer for distribution
uint32_t arrival_interval_buffer[ARRIVAL_BUFFER_SIZE];
uint16_t arrival_buffer_index = 0;

// RTT buffer for distribution (now stores response time: TX→RX)
uint32_t rtt_buffer[RTT_BUFFER_SIZE];
uint16_t rtt_buffer_index = 0;

// Response time tracking (pure ESP32 measurement)
uint32_t last_tx_timestamp = 0;  // When we last sent a state packet

// Test control
bool test_running = false;
uint8_t current_test_index = 0;
uint16_t current_test_freq = 0;
unsigned long test_start_time = 0;
bool csv_header_printed = false;  // Track if CSV header has been printed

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

// ESP-NOW receive callback - receives MotorCommand from PC (raw packet)
void OnDataRecv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (!test_running || len != sizeof(MotorCommand)) return;
    
    MotorCommand cmd;
    memcpy(&cmd, data, sizeof(cmd));
    
    if (cmd.motor_id != MOTOR_ID) return;  // Not for us
    
    uint32_t now = micros();
    
    // Update statistics
    stats.packets_received++;
    
    // DEBUG: Print first 10 received packets to verify timestamp
    static uint32_t debug_count = 0;
    if (debug_count < 10) {
        Serial.printf("[RX DEBUG #%lu] motor_id=%d, seq=%u, timestamp_us=%lu, now=%lu, pos=%.3f, vel=%.3f, torque=%.3f\n",
                      debug_count, cmd.motor_id, cmd.seq_num, cmd.timestamp_us, now, cmd.position, cmd.velocity, cmd.torque);
        debug_count++;
    }
    
    // Calculate TRUE RTT: now - timestamp echoed back from PC
    // PC echoes the timestamp_us we sent, so RTT = now - echoed_timestamp
    // This is the REAL round-trip time (ESP32→PC→ESP32)
    if (cmd.timestamp_us > 0) {
        // Sanity check: timestamp should be in the past (not from future)
        if (now > cmd.timestamp_us) {
            uint32_t rtt = now - cmd.timestamp_us;
            
            // Sanity check: RTT should be reasonable (< 100ms)
            if (rtt < 100000) {
                if (rtt_buffer_index < RTT_BUFFER_SIZE) {
                    rtt_buffer[rtt_buffer_index++] = rtt;
                }
                stats.rtt_sum_us += rtt;
                stats.rtt_count++;
                if (rtt < stats.rtt_min_us) stats.rtt_min_us = rtt;
                if (rtt > stats.rtt_max_us) stats.rtt_max_us = rtt;
            }
        }
    }
    
    // Track arrival intervals (and detect burst loss from timing)
    if (stats.last_arrival_time > 0) {
        uint32_t interval = now - stats.last_arrival_time;
        
        // BURST LOSS DETECTION using timing instead of sequence numbers
        // Expected interval at current frequency (in microseconds)
        uint32_t expected_interval = 1000000 / current_test_freq;
        
        // If interval is significantly larger than expected, packets were likely lost
        // Estimate how many packets were lost based on the time gap
        if (interval > expected_interval * 1.5) {  // At least 50% longer than expected
            uint32_t estimated_lost = (interval / expected_interval) - 1;
            
            // Categorize burst size and accumulate total
            stats.total_lost_from_timing += estimated_lost;
            
            if (estimated_lost >= 5) {
                stats.burst_loss_5plus++;
            } else if (estimated_lost == 4) {
                stats.burst_loss_4++;
            } else if (estimated_lost == 3) {
                stats.burst_loss_3++;
            } else if (estimated_lost == 2) {
                stats.burst_loss_2++;
            } else if (estimated_lost == 1) {
                stats.burst_loss_1++;
            }
        }
        
        // Sanity check: interval should be reasonable (< 1 second)
        if (interval < 1000000) {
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
    
    // Apply commanded torque
    motor.applied_torque = cmd.torque;
    
    // Track position/velocity error (commanded vs actual)
    float pos_error = fabs(cmd.position - motor.position);
    while (pos_error > PI) pos_error -= 2*PI;
    pos_error = fabs(pos_error);
    
    float vel_error = fabs(cmd.velocity - motor.velocity);
    stats.pos_error_sum += pos_error;
    stats.vel_error_sum += vel_error;
    stats.tracking_samples++;
}

void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    // Silent
}

void initStatistics() {
    memset(&stats, 0, sizeof(stats));
    stats.arrival_interval_min = 0xFFFFFFFF;
    stats.rtt_min_us = 0xFFFFFFFF;
    arrival_buffer_index = 0;
    rtt_buffer_index = 0;
    seq_num = 0;
    motor.position = 0.0f;
    motor.velocity = 0.0f;
    motor.applied_torque = 0.0f;
}

void printTestHeader() {
    Serial.println("\n========================================");
    Serial.println("Raw Packet Benchmark V2 - Motor Node");
    Serial.println("========================================");
    Serial.printf("Motor ID: %d\n", MOTOR_ID);
    Serial.printf("MAC Address: %s\n", WiFi.macAddress().c_str());
    Serial.println("Test Frequencies: 100, 200, 300, 400, 500 Hz");
    Serial.printf("Test Duration: %d seconds per frequency\n", TEST_DURATION_SEC);
    Serial.println("Packet Size: 20 bytes (matches PC)");
    Serial.println("========================================\n");
    Serial.println("⚠️ PC uses WiFi dongle in monitor mode (raw packets)");
    Serial.println("⚠️ PC computes bilateral control with Kalman");
    Serial.println("⚠️ Benchmarks COMMAND arrival (full round-trip latency)\n");
    Serial.println("Waiting for user to start test...");
    Serial.println("\n=======================================");
    Serial.println("Select frequency (or 's' for 100Hz):");
    Serial.println("  s or 0: 100 Hz (default)");
    Serial.println("  1: 200 Hz");
    Serial.println("  2: 300 Hz");
    Serial.println("  3: 400 Hz");
    Serial.println("  4: 500 Hz");
    Serial.println("========================================\n");
}

void printTestResults(uint16_t freq) {
    Serial.println("\n========================================");
    Serial.printf("RESULTS: %d Hz Test (Raw Packet)\n", freq);
    Serial.println("========================================");
    
    // CSV Header (print only once at very first test)
    if (!csv_header_printed) {
        Serial.println("\n--- CSV DATA START ---");
        Serial.println("motor_id,frequency_hz,duration_sec,packets_sent,packets_received,packets_lost,loss_rate_percent,burst_2,burst_3,burst_4,burst_5plus");
        csv_header_printed = true;
    }
    
    // Packet loss from timing analysis: sum of all burst losses
    uint32_t packets_lost_display = stats.total_lost_from_timing;
    
    float loss_rate = 0.0f;
    if (stats.packets_received > 0) {
        loss_rate = (packets_lost_display * 100.0f / stats.packets_received);
    }
    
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
    
    // Calculate RTT statistics
    float rtt_avg = (stats.rtt_count > 0) ? (stats.rtt_sum_us / (float)stats.rtt_count) : 0.0f;
    float rtt_variance = 0.0f;
    if (stats.rtt_count > 1) {
        uint16_t max_rtt_samples = (rtt_buffer_index < RTT_BUFFER_SIZE) ? rtt_buffer_index : RTT_BUFFER_SIZE;
        for (uint16_t i = 0; i < max_rtt_samples; i++) {
            float diff = rtt_buffer[i] - rtt_avg;
            rtt_variance += diff * diff;
        }
        rtt_variance /= (stats.rtt_count - 1);
    }
    float rtt_std = sqrt(rtt_variance);
    
    // Tracking performance
    float pos_error_avg = (stats.tracking_samples > 0) 
        ? (stats.pos_error_sum / stats.tracking_samples) 
        : 0.0f;
    float vel_error_avg = (stats.tracking_samples > 0) 
        ? (stats.vel_error_sum / stats.tracking_samples) 
        : 0.0f;
    
    // Display RTT values (show 0 if never measured)
    uint32_t rtt_min_display = (stats.rtt_count > 0 && stats.rtt_min_us != 0xFFFFFFFF) ? stats.rtt_min_us : 0;
    uint32_t rtt_max_display = (stats.rtt_count > 0) ? stats.rtt_max_us : 0;
    
    // Display arrival interval min (show 0 if never measured)
    uint32_t arrival_min_display = (stats.arrival_interval_count > 0 && stats.arrival_interval_min != 0xFFFFFFFF) ? stats.arrival_interval_min : 0;
    
    // Print CSV line with burst loss statistics
    Serial.printf("%d,%d,%d,%lu,%lu,%lu,%.2f,%lu,%lu,%lu,%lu\n",
                  MOTOR_ID,
                  freq,
                  TEST_DURATION_SEC,
                  stats.packets_sent,
                  stats.packets_received,
                  packets_lost_display,
                  loss_rate,
                  stats.burst_loss_2,
                  stats.burst_loss_3,
                  stats.burst_loss_4,
                  stats.burst_loss_5plus);
    
    // Human-readable summary
    Serial.println("\n--- SUMMARY ---");
    Serial.printf("Packets: Sent=%lu, Received=%lu, Lost=%lu (%.2f%%)\n", 
                  stats.packets_sent, stats.packets_received, packets_lost_display, loss_rate);
    Serial.printf("Arrival Interval: Min=%lu us, Avg=%.1f us, Max=%lu us\n",
                  arrival_min_display, arrival_avg, stats.arrival_interval_max);
    Serial.printf("Jitter: %.1f us (std dev)\n", arrival_std);
    Serial.printf("Burst Loss: 1pk=%lu, 2pk=%lu, 3pk=%lu, 4pk=%lu, 5+pk=%lu\n",
                  stats.burst_loss_1, stats.burst_loss_2, stats.burst_loss_3, stats.burst_loss_4, stats.burst_loss_5plus);
    Serial.println("---------------\n");
    
    // Output arrival interval distribution (for Python analysis script)
    Serial.printf("\nrtt_samples_%dHz:", freq);
    uint16_t max_samples = (arrival_buffer_index < ARRIVAL_BUFFER_SIZE) 
        ? arrival_buffer_index : ARRIVAL_BUFFER_SIZE;
    for (uint16_t i = 0; i < max_samples; i++) {
        Serial.printf("%lu", arrival_interval_buffer[i]);
        if (i < max_samples - 1) Serial.print(",");
    }
    Serial.println();
}

void startTest(uint8_t test_index) {
    current_test_index = test_index;
    current_test_freq = TEST_FREQUENCIES[test_index];
    test_running = true;
    test_start_time = millis();
    
    initStatistics();
    
    Serial.printf("\n[TEST %d/%d] Starting %d Hz raw packet test...\n", 
                  test_index + 1, NUM_FREQUENCIES, current_test_freq);
}

void stopTest() {
    test_running = false;
    printTestResults(current_test_freq);
    
    Serial.println("\n========================================");
    Serial.println("✅ Test completed! Results saved above.");
    Serial.println("========================================");
    Serial.println("\nSelect next frequency (or 'q' to quit):");
    Serial.println("  s or 0: 100 Hz");
    Serial.println("  1: 200 Hz");
    Serial.println("  2: 300 Hz");
    Serial.println("  3: 400 Hz");
    Serial.println("  4: 500 Hz");
    Serial.println("  q: Quit and close log file");
    Serial.println("========================================\n");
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
    esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
    
    // Set data rate
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M);
    #pragma GCC diagnostic pop
    
    // Register callbacks
    esp_now_register_recv_cb(OnDataRecv);
    esp_now_register_send_cb(OnDataSent);
    
    // Add broadcast peer
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, broadcastAddress, 6);
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.channel = 6;
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("Failed to add broadcast peer!");
        return;
    }
    
    printTestHeader();
}

void loop() {
    // Check for user input to start test with frequency index
    if (Serial.available() && !test_running) {
        char cmd = Serial.read();
        
        // Quit command - print closing message
        if (cmd == 'q' || cmd == 'Q') {
            Serial.println("\n========================================");
            Serial.println("🛑 BENCHMARK SESSION ENDED");
            Serial.println("========================================");
            Serial.println("--- CSV DATA END ---");
            Serial.println("\n💾 All results logged above.");
            Serial.println("📊 Copy the entire serial output to save as .txt file.");
            Serial.println("\nPress reset to start a new session.");
            while(1) { delay(1000); }  // Halt program
        }
        // Accept 's' or 'S' to start with default frequency (index 0 = 100 Hz)
        else if (cmd == 's' || cmd == 'S') {
            Serial.println("\n▶️  Starting benchmark at 100 Hz...");
            startTest(0);  // Start with first frequency (100 Hz)
        }
        // Accept numbers '0'-'4' for specific frequencies
        else if (cmd >= '0' && cmd <= '4') {
            uint8_t freq_index = cmd - '0';
            Serial.printf("\n▶️  Starting benchmark at %d Hz...\n", TEST_FREQUENCIES[freq_index]);
            startTest(freq_index);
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
    
    // Prepare and send motor state (as raw ESP-NOW packet)
    MotorState state;
    state.motor_id = MOTOR_ID;
    state.seq_num = seq_num++;
    state.padding = 0;
    state.timestamp_us = micros();
    state.position = motor.position;
    state.velocity = motor.velocity;
    state.torque = motor.applied_torque;
    
    // DEBUG: Print first 10 transmitted packets to verify timestamp
    static uint32_t tx_debug_count = 0;
    if (tx_debug_count < 10) {
        Serial.printf("[TX DEBUG #%lu] motor_id=%d, seq=%u, timestamp_us=%lu, pos=%.3f, vel=%.3f, torque=%.3f\n",
                      tx_debug_count, state.motor_id, state.seq_num, state.timestamp_us, 
                      state.position, state.velocity, state.torque);
        tx_debug_count++;
    }
    
    // Send via ESP-NOW (PC receives as raw packet in monitor mode)
    esp_err_t result = esp_now_send(broadcastAddress, (uint8_t*)&state, sizeof(state));
    if (result == ESP_OK) {
        stats.packets_sent++;
        last_tx_timestamp = state.timestamp_us;  // Record TX time for response time measurement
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
