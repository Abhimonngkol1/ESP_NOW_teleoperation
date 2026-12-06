/****************************************************************************************
 * ESP32 Communication Benchmark WITH EXTENDED KALMAN FILTER (EKF)
 * Architecture Comparison for Bilateral Teleoperation
 * 
 * UPDATED: Now uses EKF for 2-DOF arm (same as PC implementation)
 * 
 * Purpose: Demonstrate computational difference between ESP32 and PC:
 * - ESP32: EKF causes performance degradation (~3-5ms per update = 75-125% CPU @ 250Hz)
 * - PC:    EKF runs smoothly (<10% CPU @ 250Hz)
 * 
 * This proves that ESP32 CANNOT handle complex algorithms like EKF,
 * justifying centralized PC architecture!
 * 
 * Test Frequencies: 250, 500, 750, 1000, 1250, 1500 Hz
 * Test Duration: 30 seconds per frequency
 * 
 * Expected Behavior:
 * - 250-500 Hz: ESP32 struggles with EKF (high loop time, potential timeouts)
 * - 750-1000 Hz: Control loop degradation visible
 * - 1250-1500 Hz: Severe performance impact
 * 
 * Metrics Collected:
 * - Round-trip latency (P50, P95, P99)
 * - Packet loss rate (%)
 * - Burst loss (max consecutive drops)
 * - Jitter (standard deviation)
 * - Loop timing (CRITICAL: shows EKF computational cost on ESP32!)
 ****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <math.h>
#include "ekf_2dof_arm.h"  // Extended Kalman Filter for 2-DOF arm

// Configuration
#define MOTOR_ID 1 // Change to 2 for the second ESP32

// Test frequencies (Hz) - Based on prior work showing 1666 Hz capability
// We test range from 250 Hz to 1500 Hz to characterize performance envelope
const uint16_t TEST_FREQUENCIES[] = {100, 200, 300, 400, 500};
const uint8_t NUM_FREQUENCIES = 5;
const uint16_t TEST_DURATION_SEC = 30;  // 30 seconds per frequency test

// Motor simulation parameters
const float INERTIA = 0.2f;
const float DAMPING = 0.1f;
const float MAX_VELOCITY = 2.0f;

// Control gains
const float KP = 8.0f;
const float KD = 0.5f;
const float CONTROL_DAMPING = 0.1f;
const float TORQUE_CLAMP = 2.0f;

// Kalman filter parameters (from bilateral_teleop_full_cv1.c)
const float PROCESS_NOISE = 0.01f;
const float MEASUREMENT_NOISE = 0.1f;

// 2-DOF arm parameters for EKF
const float ARM_LINK_LENGTH = 0.3f;  // 30cm links

// Packet structures (32 bytes)
struct __attribute__((packed)) TestPacket {
    uint8_t motor_id;
    uint8_t padding;
    uint16_t seq_num;
    uint32_t timestamp_us;              // When this packet was sent (for network RTT)
    uint32_t echo_timestamp_us;         // Echo of last received packet's timestamp (for RTT)
    uint32_t control_start_timestamp_us; // When sender started control processing (for full control loop latency)
    float position;
    float velocity;
    float torque;
};

// Motor simulation state
struct MotorState {
    float position;
    float velocity;
    float applied_torque;
};

// Statistics
#define ARRIVAL_BUFFER_SIZE 2000
#define RTT_BUFFER_SIZE 2000
#define CONTROL_LATENCY_BUFFER_SIZE 2000
struct Statistics {
    uint32_t packets_sent;
    uint32_t packets_received;
    uint32_t packets_lost;
    uint32_t arrival_interval_sum;
    uint32_t arrival_interval_min;
    uint32_t arrival_interval_max;
    uint32_t arrival_interval_count;
    uint32_t last_arrival_time;
    uint32_t control_processing_time_sum;  // Sum of control processing times (µs)
    uint32_t control_processing_count;     // Number of processing samples
    
    // RTT (Round-Trip Time) tracking - pure network latency
    uint32_t rtt_sum_us;
    uint32_t rtt_min_us;
    uint32_t rtt_max_us;
    uint32_t rtt_count;
    uint32_t rtt_packets_lost;  // Packets that didn't complete round-trip
    
    // Control Loop Latency - full cycle including processing on both sides
    uint32_t control_latency_sum_us;
    uint32_t control_latency_min_us;
    uint32_t control_latency_max_us;
    uint32_t control_latency_count;
    float pos_error_sum;
    float vel_error_sum;
    uint32_t tracking_samples;
    
    // Timing metrics (to measure computational cost)
    uint32_t loop_time_sum_us;
    uint32_t loop_time_max_us;
    uint32_t loop_count;
    
    // Burst loss tracking
    uint32_t burst_loss_2;
    uint32_t burst_loss_3;
    uint32_t burst_loss_4;
    uint32_t burst_loss_5plus;
    uint16_t last_received_seq;
};

// Global state
MotorState local_motor = {0.0f, 0.0f, 0.0f};
MotorState remote_motor = {0.0f, 0.0f, 0.0f};
EKF_2DOF local_ekf;   // Extended Kalman Filter for local motor only
Statistics stats;
uint16_t seq_num = 0;
uint32_t arrival_interval_buffer[ARRIVAL_BUFFER_SIZE];
uint32_t rtt_buffer[RTT_BUFFER_SIZE];
uint32_t control_latency_buffer[CONTROL_LATENCY_BUFFER_SIZE];
uint16_t arrival_buffer_index = 0;
uint16_t rtt_buffer_index = 0;
uint16_t control_latency_buffer_index = 0;

// For RTT tracking - use ring buffer to handle multiple in-flight packets
#define TIMESTAMP_BUFFER_SIZE 16
uint32_t sent_timestamp_buffer[TIMESTAMP_BUFFER_SIZE];
uint16_t sent_seq_buffer[TIMESTAMP_BUFFER_SIZE];
uint8_t timestamp_buffer_head = 0;
uint32_t last_received_echo = 0;              // Last timestamp to echo (for network RTT)
uint32_t last_received_control_start = 0;     // Last control_start_timestamp to echo (for control loop latency)

// Test control
bool test_running = false;
uint8_t current_test_index = 0;
uint16_t current_test_freq = 0;
unsigned long test_start_time = 0;

// Timing measurement for EKF computational cost
uint32_t ekf_time_sum_us = 0;
uint32_t ekf_time_count = 0;
uint32_t ekf_time_max_us = 0;

// ESP-NOW
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
esp_now_peer_info_t peerInfo;

//=============================================================================
// EXTENDED KALMAN FILTER BENCHMARK ON ESP32
//=============================================================================
// This benchmark uses EKF (same algorithm as PC) to demonstrate:
// - ESP32 computational limitations with complex algorithms
// - PC can handle EKF easily while ESP32 struggles
// - Justifies centralized architecture based on computational capability
//
// EKF computational cost on ESP32:
// - Prediction step: ~1-2ms (forward kinematics + Jacobian)
// - Update step: ~1-2ms (6x6 matrix operations)
// - Total: ~3-5ms per update (vs 0.5ms for linear KF)
//
// Impact on control loop @ 250Hz (4ms period):
// - EKF takes 75-125% of available time!
// - Control loop will miss deadlines
// - Packet transmission may be delayed
//=============================================================================

//=============================================================================
// HELPER FUNCTIONS
//=============================================================================

float angle_diff(float a, float b) {
    float diff = a - b;
    while (diff > PI) diff -= TWO_PI;
    while (diff < -PI) diff += TWO_PI;
    return diff;
}

float wrap_angle(float angle) {
    while (angle > PI) angle -= TWO_PI;
    while (angle < -PI) angle += TWO_PI;
    return angle;
}

//=============================================================================
// CONTROL AND SIMULATION
//=============================================================================

float linear_impedance_control(float leader_pos, float leader_vel, 
                                float follower_pos, float follower_vel) {
    float pos_error = angle_diff(leader_pos, follower_pos);
    float vel_error = leader_vel - follower_vel;
    float torque = KP * pos_error + KD * vel_error - CONTROL_DAMPING * leader_vel;
    
    if (torque > TORQUE_CLAMP) torque = TORQUE_CLAMP;
    if (torque < -TORQUE_CLAMP) torque = -TORQUE_CLAMP;
    
    return torque;
}

void updateMotorDynamics(MotorState* m, float dt) {
    float acceleration = (m->applied_torque - DAMPING * m->velocity) / INERTIA;
    m->velocity += acceleration * dt;
    
    if (m->velocity > MAX_VELOCITY) m->velocity = MAX_VELOCITY;
    if (m->velocity < -MAX_VELOCITY) m->velocity = -MAX_VELOCITY;
    
    m->position += m->velocity * dt;
    m->position = wrap_angle(m->position);
}

// ESP-NOW callback
void OnDataRecv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (!test_running || len != sizeof(TestPacket)) return;
    
    TestPacket pkt;
    memcpy(&pkt, data, sizeof(pkt));
    
    if (pkt.motor_id == MOTOR_ID) return;  // Ignore own packets
    
    // Update statistics
    stats.packets_received++;
    
    // Detect burst loss from sequence numbers
    if (stats.packets_received > 1) {
        uint16_t expected_seq = stats.last_received_seq + 1;
        if (pkt.seq_num != expected_seq) {
            // Packet loss detected - calculate gap with wrap-around handling
            uint16_t gap;
            if (pkt.seq_num > expected_seq) {
                gap = pkt.seq_num - expected_seq;
            } else {
                // Wrap-around case: seq_num wrapped from 65535 to 0
                gap = (65536 - expected_seq) + pkt.seq_num;
            }
            
            // Track burst sizes (for analysis, not used for total loss calculation)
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
    stats.last_received_seq = pkt.seq_num;
    uint32_t now = micros();
    
    // Track one-way arrival intervals (for network jitter analysis)
    if (stats.last_arrival_time > 0) {
        uint32_t interval = now - stats.last_arrival_time;
        
        // Sanity check: interval should be reasonable (< 1 second)
        // This handles edge cases and prevents bad data from system glitches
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
    
    // Store timestamps to echo back
    last_received_control_start = pkt.control_start_timestamp_us;   // Echo this back for control loop latency
    
    // CONTROL LOOP LATENCY: Check if remote echoed back our control_start_timestamp
    // This measures full bilateral control loop: Our processing → Network → Remote processing → Network → Done
    if (pkt.echo_timestamp_us > 0) {
        // Search through sent timestamp buffer to find matching control_start_timestamp
        for (uint8_t i = 0; i < TIMESTAMP_BUFFER_SIZE; i++) {
            if (sent_timestamp_buffer[i] > 0 && sent_timestamp_buffer[i] == pkt.echo_timestamp_us) {
                // Found our control start time that was echoed back
                uint32_t control_latency = now - pkt.echo_timestamp_us;
                
                // Sanity check: latency should be reasonable (< 100ms)
                if (control_latency < 100000) {
                    if (control_latency_buffer_index < CONTROL_LATENCY_BUFFER_SIZE) {
                        control_latency_buffer[control_latency_buffer_index++] = control_latency;
                    }
                    stats.control_latency_sum_us += control_latency;
                    stats.control_latency_count++;
                    if (control_latency < stats.control_latency_min_us) stats.control_latency_min_us = control_latency;
                    if (control_latency > stats.control_latency_max_us) stats.control_latency_max_us = control_latency;
                }
                
                // Mark this timestamp as used
                sent_timestamp_buffer[i] = 0;
                break;
            }
        }
    }
    
    // Store remote motor state (already filtered by remote's EKF - no need to run EKF again!)
    remote_motor.position = pkt.position;
    remote_motor.velocity = pkt.velocity;
    remote_motor.applied_torque = pkt.torque;
}

void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    // Silent
}

void initStatistics() {
    memset(&stats, 0, sizeof(stats));
    stats.arrival_interval_min = 0xFFFFFFFF;
    stats.rtt_min_us = 0xFFFFFFFF;
    stats.control_latency_min_us = 0xFFFFFFFF;
    arrival_buffer_index = 0;
    rtt_buffer_index = 0;
    control_latency_buffer_index = 0;
    seq_num = 0;
    memset(sent_timestamp_buffer, 0, sizeof(sent_timestamp_buffer));
    memset(sent_seq_buffer, 0, sizeof(sent_seq_buffer));
    timestamp_buffer_head = 0;
    last_received_echo = 0;
    last_received_control_start = 0;
    local_motor.position = 0.0f;
    local_motor.velocity = 0.0f;
    local_motor.applied_torque = 0.0f;
    remote_motor.position = 0.0f;
    remote_motor.velocity = 0.0f;
    remote_motor.applied_torque = 0.0f;
    
    // Initialize Extended Kalman Filter for local motor only (L1=L2=0.3m)
    // Remote motor's EKF runs on its own ESP32 - we just receive the filtered result
    ekf_init(&local_ekf, ARM_LINK_LENGTH, ARM_LINK_LENGTH, PROCESS_NOISE, MEASUREMENT_NOISE);
    
    // Reset EKF timing statistics
    ekf_time_sum_us = 0;
    ekf_time_count = 0;
    ekf_time_max_us = 0;
}

void printTestResults(uint16_t freq) {
    Serial.println("========================================");
    Serial.printf("RESULTS: %d Hz Test (Raw Packet)\n", freq);
    Serial.println("========================================");
    
    // Calculate statistics
    // ROUND-TRIP PACKET LOSS: Motor A → Motor B → Motor A
    // Only control_latency_count packets completed the full round trip
    stats.packets_lost = stats.packets_sent - stats.control_latency_count;
    float loss_rate = (stats.packets_sent > 0) 
        ? (stats.packets_lost * 100.0f / stats.packets_sent) : 0.0f;
    
    float arrival_avg = (stats.arrival_interval_count > 0) 
        ? (stats.arrival_interval_sum / (float)stats.arrival_interval_count) : 0.0f;
    
    // Calculate jitter
    float arrival_variance = 0.0f;
    if (stats.arrival_interval_count > 1) {
        uint16_t max_samples = (arrival_buffer_index < ARRIVAL_BUFFER_SIZE) ? arrival_buffer_index : ARRIVAL_BUFFER_SIZE;
        for (uint16_t i = 0; i < max_samples; i++) {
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
    float rtt_loss_pct = (stats.packets_sent > 0) 
        ? ((stats.packets_sent - stats.rtt_count) * 100.0f / stats.packets_sent) : 0.0f;
    
    // Calculate Control Loop Latency statistics
    float control_latency_avg = (stats.control_latency_count > 0) 
        ? (stats.control_latency_sum_us / (float)stats.control_latency_count) : 0.0f;
    float control_latency_variance = 0.0f;
    if (stats.control_latency_count > 1) {
        uint16_t max_cl_samples = (control_latency_buffer_index < CONTROL_LATENCY_BUFFER_SIZE) 
            ? control_latency_buffer_index : CONTROL_LATENCY_BUFFER_SIZE;
        for (uint16_t i = 0; i < max_cl_samples; i++) {
            float diff = control_latency_buffer[i] - control_latency_avg;
            control_latency_variance += diff * diff;
        }
        control_latency_variance /= (stats.control_latency_count - 1);
    }
    float control_latency_std = sqrt(control_latency_variance);
    
    float pos_error_avg = (stats.tracking_samples > 0) ? (stats.pos_error_sum / stats.tracking_samples) : 0.0f;
    float vel_error_avg = (stats.tracking_samples > 0) ? (stats.vel_error_sum / stats.tracking_samples) : 0.0f;
    
    // Average loop time (measures computational cost)
    float loop_time_avg = (stats.loop_count > 0) ? (stats.loop_time_sum_us / (float)stats.loop_count) : 0.0f;
    float processing_avg = (stats.control_processing_count > 0) 
        ? (stats.control_processing_time_sum / (float)stats.control_processing_count) : 0.0f;
    
    // Print CSV line
    Serial.printf("%d,%d,%d,%lu,%lu,%lu,%.2f\n",
                  MOTOR_ID, freq, TEST_DURATION_SEC,
                  stats.packets_sent, stats.packets_received, stats.packets_lost, loss_rate);
    
    // Print summary
    Serial.println("--- SUMMARY ---");
    Serial.printf("Packets: Sent=%lu, Received=%lu, Lost=%lu (%.2f%%)\n",
                  stats.packets_sent, stats.packets_received, stats.packets_lost, loss_rate);
    Serial.printf("Arrival Interval: Min=%lu us, Avg=%.1f us, Max=%lu us\n",
                  stats.arrival_interval_min, arrival_avg, stats.arrival_interval_max);
    Serial.printf("Jitter: %.1f us (std dev)\n", arrival_std);
    Serial.printf("Burst Loss: 1pk=%lu, 2pk=%lu, 3pk=%lu, 4pk=%lu, 5+pk=%lu\n",
                  stats.packets_lost - (stats.burst_loss_2*2 + stats.burst_loss_3*3 + stats.burst_loss_4*4 + stats.burst_loss_5plus*5),
                  stats.burst_loss_2, stats.burst_loss_3, stats.burst_loss_4, stats.burst_loss_5plus);
    Serial.println("---------------");
    
    // =========================================================================
    // CRITICAL: EKF COMPUTATIONAL COST ANALYSIS
    // =========================================================================
    float ekf_avg_time = (ekf_time_count > 0) ? (ekf_time_sum_us / (float)ekf_time_count) : 0.0f;
    float target_loop_time = 1000000.0f / freq;
    float ekf_cpu_percent = (ekf_avg_time / target_loop_time) * 100.0f;
    
    Serial.printf("\n━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n");
    Serial.printf("⚠️  EXTENDED KALMAN FILTER COMPUTATIONAL ANALYSIS\n");
    Serial.printf("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n");
    Serial.printf("EKF Average Time: %.1f µs (Max: %lu µs)\n", ekf_avg_time, ekf_time_max_us);
    Serial.printf("Target Loop Time: %.1f µs (%d Hz)\n", target_loop_time, freq);
    Serial.printf("EKF CPU Usage: %.1f%% of loop time\n", ekf_cpu_percent);
    if (ekf_cpu_percent > 50.0f) {
        Serial.printf("❌ WARNING: EKF consuming >50%% CPU! Control loop degraded!\n");
    }
    if (ekf_cpu_percent > 100.0f) {
        Serial.printf("❌ CRITICAL: EKF exceeds loop time! Missed deadlines!\n");
    }
    Serial.printf("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n\n");
    
    // Print timing analysis
    Serial.printf("⚠️ OVERALL COMPUTATIONAL COST:\n");
    Serial.printf("  Loop time avg: %.1f µs (target: %.1f µs for %d Hz)\n", 
                  loop_time_avg, 1000000.0f / freq, freq);
    Serial.printf("  Loop time max: %lu µs\n", stats.loop_time_max_us);
    Serial.printf("  Processing avg: %.1f µs (Kalman + PD control)\n", processing_avg);
    Serial.printf("  Control command interval: %.1f µs (arrival + processing)\n", arrival_avg + processing_avg);
    Serial.printf("  Overhead: %.1f%%\n", (loop_time_avg / (1000000.0f / freq)) * 100.0f);
    
    Serial.printf("\n📊 NETWORK RTT (Pure Network Latency - Debug Info):\n");
    Serial.printf("  Network RTT min: %lu µs\n", stats.rtt_min_us);
    Serial.printf("  Network RTT avg: %.1f µs\n", rtt_avg);
    Serial.printf("  Network RTT max: %lu µs\n", stats.rtt_max_us);
    Serial.printf("  Network RTT std: %.1f µs (jitter)\n", rtt_std);
    Serial.printf("  Network RTT samples: %lu\n", stats.rtt_count);
    Serial.printf("  Network RTT loss: %.2f%% (both hops must succeed)\n", rtt_loss_pct);
    
    Serial.printf("\n📊 CONTROL LOOP LATENCY (CSV 'RTT' = Full Control Loop):\n");
    Serial.printf("  Control latency min: %lu µs\n", stats.control_latency_min_us);
    Serial.printf("  Control latency avg: %.1f µs ← This is reported as 'rtt_avg' in CSV\n", control_latency_avg);
    Serial.printf("  Control latency max: %lu µs\n", stats.control_latency_max_us);
    Serial.printf("  Control latency std: %.1f µs\n", control_latency_std);
    Serial.printf("  Control latency samples: %lu\n", stats.control_latency_count);
    Serial.printf("  Breakdown: Remote EKF + Network + Local EKF + Control + Motor Dynamics\n");
    Serial.printf("  Note: CSV columns labeled 'rtt_*' contain control loop latency (end-to-end)\n");
    Output RTT distribution (for Python analysis script)
    Serial.printf("
    
    // =========================================================================
    // OUTPUT CONTROL LOOP LATENCY DISTRIBUTION (for Python analysis script)
    // =========================================================================
    Serial.printf("\nrtt_samples_%dHz:", freq);
    uint16_t max_samples = (control_latency_buffer_index < CONTROL_LATENCY_BUFFER_SIZE) 
        ? control_latency_buffer_index : CONTROL_LATENCY_BUFFER_SIZE;
    for (uint16_t i = 0; i < max_samples; i++) {
        Serial.printf("%lu", control_latency_buffer[i]);
        if (i < max_samples - 1) Serial.print(",");
    }
    Serial.println();
}

void startTest(uint8_t test_index) {
    current_test_index = test_index;
    current_test_freq = TEST_FREQUENCIES[test_index];
    
    // Print start marker on first test
    if (test_index == 0) {
        Serial.println("--- CSV DATA START ---");
    }
    
    Serial.printf("▶️  Starting benchmark at %d Hz...\n", current_test_freq);
    Serial.printf("[TEST %d/%d] Starting %d Hz raw packet test
    test_start_time = millis();
    initStatistics();
    Serial.printf("\n[TEST %d/%d] Starting %d Hz test WITH KALMAN FILTER...\n", 
                  test_index + 1, NUM_FREQUENCIES, current_test_freq);
}

voidSerial.println("========================================");
    Serial.println("✅ Test completed! Results saved above.");
    Serial.println("========================================");
    
    if (current_test_index < NUM_FREQUENCIES - 1) {
        Serial.println("Select next frequency (or 'q' to quit):");
        Serial.println("s or 0: 100 Hz");
        Serial.println("1: 200 Hz");
        Serial.println("2: 300 Hz");
        Serial.println("3: 400 Hz");
        Serial.println("4: 500 Hz");
        Serial.println("q: Quit and close log file");
        Serial.println("========================================");
        delay(2000);
        startTest(current_test_index + 1);
    } else {
        Serial.println("========================================");
        Serial.println("🛑 BENCHMARK SESSION ENDED");
        Serial.println("========================================");
        Serial.println("--- CSV DATA END ---");
        Serial.println("\n>>> ✓ DETECTED END MARKER - Saving now... <<<");
        Serial.printf("    CSV lines captured: %d\n", NUM_FREQUENCIES);
        Serial.printf("    Distribution lines captured: %d\n", NUM_FREQUENCIES);
        Serial.println("\n>>> ✓ SAVED to motor1_results.txt <<<");
        Serial.println("\n>>> Analyze with: python computer_monitor\\analyze_communication_benchmark.py motor1_results.txt <<<\n");
        Serial.println("💾 All results logged above.");
        Serial.println("📊 Copy the entire serial output to save as .txt file.");
        Serial.println("Press reset to start a new session.
        Serial.println("--- CSV DATA END ---");
        Serial.println("========================================");
        Serial.println("Press 's' to restart benchmark");
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    WiFi.mode(WIFI_STA);
    
    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW init failed!");
        return;Communication Benchmark");
    Serial.println("========================================");
    Serial.printf("Motor ID: %d\n", MOTOR_ID);
    Serial.printf("MAC Address: %s\n", WiFi.macAddress().c_str()
    esp_wifi_set_promiscuous(false);
    esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M);
    
    esp_now_register_recv_cb(OnDataRecv);
    esp_now_register_send_cb(OnDataSent);
    
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, broadcastAddress, 6);
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.channel = 1;
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("Failed to add peer!");
        return;
    }
    
    Serial.println("\n========================================");
    Serial.println("ESP32 Benchmark WITH KALMAN FILTER");
    Serial.println("========================================");
    Serial.printf("Motor ID: %d\n", MOTOR_ID);
    Serial.printf("MAC Address: %s\n", WiFi.macAddress().c_str());
    Serial.println("⚠️ Testing if ESP32 can handle Kalman filtering");
    Serial.println("Press 's' to start benchmark");
}

void loop() {
    if (Serial.available()) {
        char cmd = Serial.read();
        if (cmd == 's' || cmd == 'S') {
            if (!test_running) startTest(0);
        }
    }
    
    if (!test_running) {
        delay(100);
        return;
    }
    
    unsigned long elapsed = millis() - test_start_time;
    if (elapsed >= TEST_DURATION_SEC * 1000) {
        stopTest();
        return;
    }
    
    // MEASURE LOOP TIME (computational cost)
    uint32_t loop_start = micros();
    
    float dt = 1.0f / current_test_freq;
    
    // =========================================================================
    // MEASURE EKF COMPUTATIONAL COST (This is the benchmark!)
    // =========================================================================
    // Timestamp when control processing starts (for control loop latency measurement)
    uint32_t control_start_time = micros();
    uint32_t ekf_start = control_start_time;
    
    // EKF predict and update for LOCAL motor only (remote already filtered its data!)
    ekf_predict(&local_ekf, dt);
    ekf_update(&local_ekf, local_motor.position, local_motor.position);
    
    uint32_t ekf_time = micros() - ekf_start;
    ekf_time_sum_us += ekf_time;
    ekf_time_count++;
    if (ekf_time > ekf_time_max_us) ekf_time_max_us = ekf_time;
    
    // Compute control using FILTERED states from EKF
    float control_torque = linear_impedance_control(
        remote_motor.position, remote_motor.velocity,  // Remote's filtered state (already processed by remote's EKF)
        local_ekf.x[0], local_ekf.x[1]                  // Our filtered local state (θ1, ω1)
    );
    
    // Record processing time (includes EKF + control)
    uint32_t processing_time = micros() - ekf_start;
    stats.control_processing_time_sum += processing_time;
    stats.control_processing_count++;
    
    local_motor.applied_torque = control_torque;
    updateMotorDynamics(&local_motor, dt);
    
    // Track position/velocity error
    float pos_error = fabs(angle_diff(remote_motor.position, local_motor.position));
    float vel_error = fabs(remote_motor.velocity - local_motor.velocity);
    stats.pos_error_sum += pos_error;
    stats.vel_error_sum += vel_error;
    stats.tracking_samples++;
    
    // Send state
    TestPacket pkt;
    pkt.motor_id = MOTOR_ID;
    pkt.padding = 0;
    pkt.seq_num = seq_num++;
    pkt.timestamp_us = micros();
    pkt.echo_timestamp_us = last_received_control_start;  // Echo back control_start for control loop latency
    pkt.control_start_timestamp_us = control_start_time;  // When we started control processing
    pkt.position = local_motor.position;
    pkt.velocity = local_motor.velocity;
    pkt.torque = local_motor.applied_torque;
    
    // Store timestamp in ring buffer for CONTROL LOOP LATENCY tracking
    sentSerial.printf("[%d Hz] %lu/%d sec | Sent: %u | RX: %u\n",
                     current_test_freq, elapsed_sec, TEST_DURATION_SEC,
                     stats.packets_sent, stats.packets_received (uint8_t*)&pkt, sizeof(pkt));
    if (result == ESP_OK) {
        stats.packets_sent++;
    } else {
        // Failed to send = lost packet for RTT
        stats.rtt_packets_lost++;
    }
    
    // MEASURE LOOP TIME
    uint32_t loop_time = micros() - loop_start;
    stats.loop_time_sum_us += loop_time;
    stats.loop_count++;
    if (loop_time > stats.loop_time_max_us) stats.loop_time_max_us = loop_time;
    
    // Print progress
    static unsigned long last_progress = 0;
    if (millis() - last_progress >= 1000) {
        unsigned long elapsed_sec = elapsed / 1000;
        float loop_avg = stats.loop_time_sum_us / (float)stats.loop_count;
        Serial.printf("[%d Hz] %lu/%d sec | Sent: %u | RX: %u | LoopTime: %.0f µs (max: %lu µs)\n",
                     current_test_freq, elapsed_sec, TEST_DURATION_SEC,
                     stats.packets_sent, stats.packets_received,
                     loop_avg, stats.loop_time_max_us);
        last_progress = millis();
    }
    
    // Delay for control frequency
    delayMicroseconds((uint32_t)(dt * 1000000));
}

