/*
 * Full C Implementation of Bilateral Teleoperation Control
 * Based on monitor_with_metrics.py with optimized linear control
 * 
 * Features:
 * - Kalman filtering for position/velocity estimation
 * - Disturbance observer for external force estimation
 * - Linear impedance control (constant gains for maximum speed)
 * - Metrics tracking (latency, packet loss, errors)
 * - CSV logging for post-experiment Python analysis
 * 
 * Compile: gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread
 * Run: sudo ./bilateral_teleop_full_c wlp1s0
 */

#define _POSIX_C_SOURCE 199309L
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>  // For CPU affinity
#include <errno.h>  // For errno, EINTR, EAGAIN

// Network headers
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>

//=============================================================================
// CONFIGURATION
//=============================================================================

#define MAX_PACKET_LEN 1000
#define CONTROL_LOOP_HZ 250    // Control loop frequency (500 Hz)
#define PRINT_INTERVAL_SEC 5.0      // Status update interval
#define MAX_HISTORY_SIZE 1000       // History buffer for smoothing

// Debug settings
#define DEBUG_PACKET_DETAIL 1       // Show detailed packet info every N packets
#define DEBUG_PACKET_INTERVAL 500    // Show details every 500 packets
#define DEBUG_QUEUE_STATUS 1        // Show queue/threading status
#define DEBUG_PARSE_ERRORS 1        // Show parse error details

// Motor IDs (from ESP32)
#define MOTOR_ID_1 1
#define MOTOR_ID_2 2

// Control parameters (Linear impedance control)
#define KP 8.0                      // Proportional gain (constant)
#define KD 0.5                      // Derivative gain (constant)
#define DAMPING 0.1                 // Damping coefficient
#define TORQUE_CLAMP 2.0            // Max torque (Nm)

// Kalman filter parameters
#define PROCESS_NOISE 0.01
#define MEASUREMENT_NOISE 0.1

// Disturbance observer
#define MOTOR_INERTIA 0.01          // GM8018 rotor inertia (kg⋅m²)
#define DISTURBANCE_HISTORY_SIZE 10 // Moving average window

// Math constants (in case not defined)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ESP32 addresses - CONFIGURED WITH YOUR ACTUAL ESP32 MAC ADDRESSES!
// Motor 1 MAC: A8:42:E3:CA:2D:E4 (verified from espnow_receiver output)
// Motor 2 MAC: AC:67:B2:2A:7A:40 (verified from espnow_receiver output)
//
// ⚠️  STRICT MAC WHITELIST FILTERING ⚠️
// Only packets from these MAC addresses will be processed.
// All other ESP32s (even with correct motor_id) will be ignored.
// This prevents interference from nearby ESP32 devices.
//
static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};  // Motor 1 ✅
static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};  // Motor 2 ✅

// WiFi dongle MAC (ignore our own transmitted packets - don't waste CPU parsing them)
static uint8_t PC_WIFI_MAC[6] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};  // PC WiFi dongle 

//=============================================================================
// BPF FILTER (ESP-NOW packets)
//=============================================================================

#define FILTER_LENGTH 20
static struct sock_filter bpfcode[FILTER_LENGTH] = {
    { 0x30, 0, 0, 0x00000003 },  { 0x64, 0, 0, 0x00000008 },
    { 0x7,  0, 0, 0x00000000 },  { 0x30, 0, 0, 0x00000002 },
    { 0x4c, 0, 0, 0x00000000 },  { 0x7,  0, 0, 0x00000000 },
    { 0x50, 0, 0, 0x00000000 },  { 0x54, 0, 0, 0x000000fc },
    { 0x15, 0, 10, 0x000000d0 }, { 0x40, 0, 0, 0x00000018 },
    { 0x15, 0, 8, 0x7f18fe34 },  { 0x50, 0, 0, 0x00000020 },
    { 0x15, 0, 6, 0x000000dd },  { 0x40, 0, 0, 0x00000021 },
    { 0x54, 0, 0, 0x00ffffff },  { 0x15, 0, 3, 0x0018fe34 },
    { 0x50, 0, 0, 0x00000025 },  { 0x15, 0, 1, 0x00000004 },
    { 0x6,  0, 0, 0x00040000 },  { 0x6,  0, 0, 0x00000000 },
};

//=============================================================================
// DATA STRUCTURES
//=============================================================================

// Motor state from ESP32 - 24 bytes with explicit padding to match Python '<BxHxxxxIfff'
// Python format: motor_id(1) + pad(1) + seq_num(2) + pad(4) + timestamp(4) + pos(4) + vel(4) + torque(4)
// This 24-byte format works correctly with the 255-packet-increment sequence numbers
typedef struct __attribute__((packed)) {
    uint8_t motor_id;      // Offset 0 (1 byte)
    uint8_t padding1;      // Offset 1 (1 byte)
    uint16_t seq_num;      // Offset 2-3 (2 bytes)
    uint8_t padding2[4];   // Offset 4-7 (4 bytes) - explicit padding
    uint32_t timestamp_us; // Offset 8-11 (4 bytes)
    float position;        // Offset 12-15 (4 bytes, rad)
    float velocity;        // Offset 16-19 (4 bytes, rad/s)
    float torque;          // Offset 20-23 (4 bytes, N⋅m)
} MotorState;  // Total: 24 bytes (matches Python)

// Control command to ESP32 (24 bytes) - MUST MATCH ESP32 ComputerCommand AND Python '<BBxxfffff'
// Python format: '<BBxxfffff' = motor_id, padding, 2 bytes padding, 5 floats
typedef struct __attribute__((packed)) {
    uint8_t motor_id;       // Offset 0: Which motor (1 or 2)
    uint8_t padding1;       // Offset 1: Padding byte
    uint8_t padding2;       // Offset 2: Explicit padding (xx in Python)
    uint8_t padding3;       // Offset 3: Explicit padding (xx in Python)
    float position;         // Offset 4-7: Target position (rad)
    float velocity;         // Offset 8-11: Target velocity (rad/s)
    float torque;           // Offset 12-15: Torque command (Nm)
    float timestamp;        // Offset 16-19: Computer timestamp (us)
    float reserved;         // Offset 20-23: Reserved
} MotorCommand;  // Total: 24 bytes (matches Python '<BBxxfffff')

// Kalman filter state
typedef struct {
    double x[2];           // State: [position, velocity]
    double P[2][2];        // Covariance matrix
    double F[2][2];        // State transition matrix
    double Q[2][2];        // Process noise covariance
    double R[2][2];        // Measurement noise covariance
    double H[2][2];        // Measurement matrix
    int initialized;
    double last_dt;
} KalmanFilter;

// Disturbance observer
typedef struct {
    double disturbance;
    double last_vel;
    double last_time_us;
    double history[DISTURBANCE_HISTORY_SIZE];
    int history_index;
    int history_count;
} DisturbanceObserver;

// Motor data with Kalman filter and disturbance observer
typedef struct {
    // Raw data from ESP32
    MotorState raw_state;
    uint8_t src_mac[6];
    double last_update_time;
    uint64_t packet_count;
    uint16_t last_seq_num;
    int seq_initialized;        // Flag: 1 if we've seen at least one packet (for loss calculation)
    uint64_t packets_lost;
    int fresh;  // 1 if data is fresh, 0 if stale
    
    // Kalman filtered state
    KalmanFilter kf;
    double filtered_position;
    double filtered_velocity;
    
    // Disturbance observer
    DisturbanceObserver dobs;
    
    // Last commanded torque (for disturbance observer)
    double last_commanded_torque;
    
    // Debug/performance tracking
    uint64_t packets_processed;  // Successfully parsed and routed
    uint64_t packets_stale;      // Marked as stale (used by control loop)
    double last_packet_time;     // Timestamp of last packet
    double max_dt;               // Max time between packets
} MotorData;

// Global statistics
typedef struct {
    uint64_t total_packets_rx;
    uint64_t parse_errors;
    uint64_t commands_sent;
    uint64_t commands_failed;
    double start_time;
    double position_error_sum;
    double position_error_count;
    double velocity_error_sum;
    double velocity_error_count;
    double latency_sum_us;
    double latency_count;
    
    // Debug: packet flow tracking
    uint64_t packets_routed_m1;
    uint64_t packets_routed_m2;
    uint64_t packets_unknown_motor;
    uint64_t packets_dropped_lock;  // Couldn't acquire mutex
    
    // RTT (Round-Trip Time) tracking
    double rtt_sum_ms;              // Sum of all RTT measurements (ms)
    uint64_t rtt_count;             // Number of RTT measurements
    double rtt_min_ms;              // Minimum RTT seen
    double rtt_max_ms;              // Maximum RTT seen
    double last_command_time_m1;    // Timestamp when last command sent to M1
    double last_command_time_m2;    // Timestamp when last command sent to M2
    
    // Kalman filter performance tracking
    double kalman_innovation_sum_m1;  // Sum of position innovations (raw - predicted)
    double kalman_innovation_sum_m2;
    uint64_t kalman_update_count_m1;
    uint64_t kalman_update_count_m2;
} Statistics;

//=============================================================================
// GLOBAL STATE
//=============================================================================

static volatile int running = 1;
static int sockfd = -1;       // RX socket (with BPF filter)
static int tx_sockfd = -1;    // TX socket (no filter, for sending packets)
static MotorData motor1_data;
static MotorData motor2_data;
static Statistics stats;
static pthread_mutex_t motor1_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t motor2_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;
static FILE *log_file = NULL;
static int iteration_count = 0;

//=============================================================================
// UTILITY FUNCTIONS
//=============================================================================

// Get current time in seconds
double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// Get current time in microseconds
uint64_t get_time_us() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000);
}

// Signal handler for clean exit
void signal_handler(int sig) {
    static int signal_count = 0;
    signal_count++;
    
    if (signal_count == 1) {
        printf("\n\n[Signal] Caught signal %d, shutting down gracefully...\n", sig);
        running = 0;
    } else if (signal_count == 2) {
        printf("\n[Signal] Forcing immediate exit (signal received twice)\n");
        if (log_file) fclose(log_file);
        if (sockfd >= 0) close(sockfd);
        if (tx_sockfd >= 0) close(tx_sockfd);
        exit(1);
    } else {
        // Hard exit on third signal
        exit(1);
    }
}

// Wrap angle to [0, 2π)
double wrap_angle(double angle) {
    while (angle >= 2.0 * M_PI) angle -= 2.0 * M_PI;
    while (angle < 0.0) angle += 2.0 * M_PI;
    return angle;
}

// Angular difference (handles wraparound)
double angle_diff(double a, double b) {
    double diff = a - b;
    if (diff > M_PI) diff -= 2.0 * M_PI;
    else if (diff < -M_PI) diff += 2.0 * M_PI;
    return diff;
}

// Set thread CPU affinity and priority
void set_thread_affinity_and_priority(int cpu_core, int priority) {
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(cpu_core, &cpuset);
    
    if (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) == 0) {
        printf("[Thread] Pinned to CPU %d\n", cpu_core);
    }
    
    if (priority > 0) {
        struct sched_param param;
        param.sched_priority = priority;
        if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) == 0) {
            printf("[Thread] Set real-time priority %d\n", priority);
        }
    }
}

//=============================================================================
// KALMAN FILTER IMPLEMENTATION
//=============================================================================

void kalman_init(KalmanFilter *kf) {
    memset(kf, 0, sizeof(KalmanFilter));
    
    // Initial covariance
    kf->P[0][0] = 1.0;
    kf->P[1][1] = 1.0;
    
    // Process noise
    kf->Q[0][0] = PROCESS_NOISE;
    kf->Q[1][1] = PROCESS_NOISE;
    
    // Measurement noise
    kf->R[0][0] = MEASUREMENT_NOISE;
    kf->R[1][1] = MEASUREMENT_NOISE;
    
    // Measurement matrix (identity - we measure both states)
    kf->H[0][0] = 1.0;
    kf->H[1][1] = 1.0;
    
    kf->initialized = 0;
    kf->last_dt = 0.001;  // Default 1ms
}

void kalman_predict(KalmanFilter *kf, double dt) {
    if (!kf->initialized || dt <= 0 || dt > 0.1) return;
    
    kf->last_dt = dt;
    
    // State transition matrix: F = [1 dt; 0 1]
    kf->F[0][0] = 1.0;
    kf->F[0][1] = dt;
    kf->F[1][0] = 0.0;
    kf->F[1][1] = 1.0;
    
    // Predict state: x = F * x
    double x_new[2];
    x_new[0] = kf->F[0][0] * kf->x[0] + kf->F[0][1] * kf->x[1];
    x_new[1] = kf->F[1][0] * kf->x[0] + kf->F[1][1] * kf->x[1];
    
    // Wrap position
    x_new[0] = wrap_angle(x_new[0]);
    
    kf->x[0] = x_new[0];
    kf->x[1] = x_new[1];
    
    // Predict covariance: P = F * P * F^T + Q
    double P_new[2][2];
    P_new[0][0] = kf->F[0][0] * (kf->F[0][0] * kf->P[0][0] + kf->F[0][1] * kf->P[1][0]) +
                  kf->F[0][1] * (kf->F[0][0] * kf->P[0][1] + kf->F[0][1] * kf->P[1][1]) + kf->Q[0][0];
    P_new[0][1] = kf->F[0][0] * (kf->F[1][0] * kf->P[0][0] + kf->F[1][1] * kf->P[1][0]) +
                  kf->F[0][1] * (kf->F[1][0] * kf->P[0][1] + kf->F[1][1] * kf->P[1][1]);
    P_new[1][0] = kf->F[1][0] * (kf->F[0][0] * kf->P[0][0] + kf->F[0][1] * kf->P[1][0]) +
                  kf->F[1][1] * (kf->F[0][0] * kf->P[0][1] + kf->F[0][1] * kf->P[1][1]);
    P_new[1][1] = kf->F[1][0] * (kf->F[1][0] * kf->P[0][0] + kf->F[1][1] * kf->P[1][0]) +
                  kf->F[1][1] * (kf->F[1][0] * kf->P[0][1] + kf->F[1][1] * kf->P[1][1]) + kf->Q[1][1];
    
    memcpy(kf->P, P_new, sizeof(P_new));
}

void kalman_update(KalmanFilter *kf, double position, double velocity) {
    if (!kf->initialized) {
        // Initialize with first measurement
        kf->x[0] = position;
        kf->x[1] = velocity;
        kf->initialized = 1;
        return;
    }
    
    // Handle angular wraparound
    double pos_diff = angle_diff(position, kf->x[0]);
    double z[2] = {kf->x[0] + pos_diff, velocity};
    
    // Innovation: y = z - H * x
    double y[2];
    y[0] = z[0] - (kf->H[0][0] * kf->x[0] + kf->H[0][1] * kf->x[1]);
    y[1] = z[1] - (kf->H[1][0] * kf->x[0] + kf->H[1][1] * kf->x[1]);
    
    // Innovation covariance: S = H * P * H^T + R
    double S[2][2];
    S[0][0] = kf->H[0][0] * (kf->H[0][0] * kf->P[0][0] + kf->H[0][1] * kf->P[1][0]) +
              kf->H[0][1] * (kf->H[0][0] * kf->P[0][1] + kf->H[0][1] * kf->P[1][1]) + kf->R[0][0];
    S[0][1] = kf->H[0][0] * (kf->H[1][0] * kf->P[0][0] + kf->H[1][1] * kf->P[1][0]) +
              kf->H[0][1] * (kf->H[1][0] * kf->P[0][1] + kf->H[1][1] * kf->P[1][1]);
    S[1][0] = kf->H[1][0] * (kf->H[0][0] * kf->P[0][0] + kf->H[0][1] * kf->P[1][0]) +
              kf->H[1][1] * (kf->H[0][0] * kf->P[0][1] + kf->H[0][1] * kf->P[1][1]);
    S[1][1] = kf->H[1][0] * (kf->H[1][0] * kf->P[0][0] + kf->H[1][1] * kf->P[1][0]) +
              kf->H[1][1] * (kf->H[1][0] * kf->P[0][1] + kf->H[1][1] * kf->P[1][1]) + kf->R[1][1];
    
    // Kalman gain: K = P * H^T * S^-1
    double det = S[0][0] * S[1][1] - S[0][1] * S[1][0];
    if (fabs(det) < 1e-10) return;  // Singular matrix
    
    double S_inv[2][2];
    S_inv[0][0] = S[1][1] / det;
    S_inv[0][1] = -S[0][1] / det;
    S_inv[1][0] = -S[1][0] / det;
    S_inv[1][1] = S[0][0] / det;
    
    double K[2][2];
    K[0][0] = (kf->P[0][0] * kf->H[0][0] + kf->P[0][1] * kf->H[1][0]) * S_inv[0][0] +
              (kf->P[0][0] * kf->H[0][1] + kf->P[0][1] * kf->H[1][1]) * S_inv[1][0];
    K[0][1] = (kf->P[0][0] * kf->H[0][0] + kf->P[0][1] * kf->H[1][0]) * S_inv[0][1] +
              (kf->P[0][0] * kf->H[0][1] + kf->P[0][1] * kf->H[1][1]) * S_inv[1][1];
    K[1][0] = (kf->P[1][0] * kf->H[0][0] + kf->P[1][1] * kf->H[1][0]) * S_inv[0][0] +
              (kf->P[1][0] * kf->H[0][1] + kf->P[1][1] * kf->H[1][1]) * S_inv[1][0];
    K[1][1] = (kf->P[1][0] * kf->H[0][0] + kf->P[1][1] * kf->H[1][0]) * S_inv[0][1] +
              (kf->P[1][0] * kf->H[0][1] + kf->P[1][1] * kf->H[1][1]) * S_inv[1][1];
    
    // Update state: x = x + K * y
    kf->x[0] += K[0][0] * y[0] + K[0][1] * y[1];
    kf->x[1] += K[1][0] * y[0] + K[1][1] * y[1];
    
    // Wrap position
    kf->x[0] = wrap_angle(kf->x[0]);
    
    // Update covariance: P = (I - K * H) * P
    double IKH[2][2];
    IKH[0][0] = 1.0 - (K[0][0] * kf->H[0][0] + K[0][1] * kf->H[1][0]);
    IKH[0][1] = -(K[0][0] * kf->H[0][1] + K[0][1] * kf->H[1][1]);
    IKH[1][0] = -(K[1][0] * kf->H[0][0] + K[1][1] * kf->H[1][0]);
    IKH[1][1] = 1.0 - (K[1][0] * kf->H[0][1] + K[1][1] * kf->H[1][1]);
    
    double P_new[2][2];
    P_new[0][0] = IKH[0][0] * kf->P[0][0] + IKH[0][1] * kf->P[1][0];
    P_new[0][1] = IKH[0][0] * kf->P[0][1] + IKH[0][1] * kf->P[1][1];
    P_new[1][0] = IKH[1][0] * kf->P[0][0] + IKH[1][1] * kf->P[1][0];
    P_new[1][1] = IKH[1][0] * kf->P[0][1] + IKH[1][1] * kf->P[1][1];
    
    memcpy(kf->P, P_new, sizeof(P_new));
}

//=============================================================================
// DISTURBANCE OBSERVER IMPLEMENTATION
//=============================================================================

void dobs_init(DisturbanceObserver *dobs) {
    memset(dobs, 0, sizeof(DisturbanceObserver));
}

double dobs_estimate(DisturbanceObserver *dobs, double measured_vel, double commanded_torque, double current_time_us) {
    if (dobs->last_time_us > 0) {
        double dt = (current_time_us - dobs->last_time_us) / 1e6;
        
        if (dt > 0 && dt < 0.1) {  // Sanity check
            // Predicted acceleration from commanded torque
            double predicted_accel = commanded_torque / MOTOR_INERTIA;
            
            // Measured acceleration
            double measured_accel = (measured_vel - dobs->last_vel) / dt;
            
            // Disturbance = model mismatch
            double raw_disturbance = (measured_accel - predicted_accel) * MOTOR_INERTIA;
            
            // Add to history for smoothing
            dobs->history[dobs->history_index] = raw_disturbance;
            dobs->history_index = (dobs->history_index + 1) % DISTURBANCE_HISTORY_SIZE;
            if (dobs->history_count < DISTURBANCE_HISTORY_SIZE) {
                dobs->history_count++;
            }
            
            // Compute average
            double sum = 0.0;
            for (int i = 0; i < dobs->history_count; i++) {
                sum += dobs->history[i];
            }
            dobs->disturbance = sum / dobs->history_count;
        }
    }
    
    dobs->last_vel = measured_vel;
    dobs->last_time_us = current_time_us;
    
    return dobs->disturbance;
}

//=============================================================================
// CONTROL ALGORITHMS
//=============================================================================

/**
 * Linear Impedance Control (Optimized for Speed)
 * 
 * Simple linear controller with constant gains:
 *   torque = Kp * pos_error + Kd * vel_error - damping * leader_vel + disturbance_comp
 * 
 * This is faster than adaptive/nonlinear control because:
 * - No conditional logic or mode switching
 * - No velocity-dependent or error-dependent gain calculations
 * - Straight-through computation with minimal branches
 * - Predictable execution time
 */
double linear_impedance_control(
    double leader_pos, double leader_vel,
    double follower_pos, double follower_vel,
    double disturbance
) {
    // Position and velocity errors
    double pos_error = angle_diff(leader_pos, follower_pos);
    double vel_error = leader_vel - follower_vel;
    
    // Simple linear impedance control
    double torque = (KP * pos_error) + (KD * vel_error) - (DAMPING * leader_vel);
    
    // Disturbance compensation (feed-forward)
    double disturbance_compensation = -0.5 * disturbance;
    torque += disturbance_compensation;
    
    // Torque clamping (safety limit)
    if (torque > TORQUE_CLAMP) torque = TORQUE_CLAMP;
    if (torque < -TORQUE_CLAMP) torque = -TORQUE_CLAMP;
    
    return torque;
}

//=============================================================================
// NETWORKING
//=============================================================================

// Compare MAC addresses
int mac_equals(uint8_t *mac1, uint8_t *mac2) {
    return memcmp(mac1, mac2, 6) == 0;
}

// Print MAC address
void print_mac(uint8_t *mac) {
    printf("%02X:%02X:%02X:%02X:%02X:%02X", 
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void extract_mac(uint8_t *packet, int radiotap_len, uint8_t *mac) {
    memcpy(mac, packet + radiotap_len + 10, 6);
}

int parse_espnow_data(uint8_t *packet, int len, MotorState *state, uint8_t *src_mac) {
    // Calculate radiotap header length
    int radiotap_len = packet[2] | (packet[3] << 8);
    
    if (radiotap_len < 0 || radiotap_len > len - 50) {
#if DEBUG_PARSE_ERRORS
        static int err_count = 0;
        if (err_count++ < 5) {
            printf("[Parse Error] Invalid radiotap_len=%d (packet_len=%d)\n", radiotap_len, len);
        }
#endif
        return -1;
    }
    
    // Extract source MAC
    extract_mac(packet, radiotap_len, src_mac);
    
    // ESP-NOW data offset
    int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;
    
    if (data_offset + (int)sizeof(MotorState) > len) {
#if DEBUG_PARSE_ERRORS
        static int err_count2 = 0;
        if (err_count2++ < 5) {
            printf("[Parse Error] Packet too short: data_offset=%d + state_size=%lu > len=%d\n",
                   data_offset, sizeof(MotorState), len);
        }
#endif
        return -2;
    }
    
    // Copy the 24-byte MotorState struct directly
    memcpy(state, packet + data_offset, sizeof(MotorState));
    
    return 0;
}

// Debug: Print detailed packet information
void debug_print_packet(uint64_t pkt_num, MotorState *state, uint8_t *src_mac, const char *routing_info) {
    printf("\n");
    printf("═══════════════════════════════════════════════════════════════════\n");
    printf("PACKET #%lu DETAILS\n", pkt_num);
    printf("═══════════════════════════════════════════════════════════════════\n");
    printf("Source MAC:     ");
    print_mac(src_mac);
    printf("\n");
    printf("Motor ID:       %d\n", state->motor_id);
    printf("Sequence:       %u (0x%04X)\n", state->seq_num, state->seq_num);
    printf("Timestamp:      %u us\n", state->timestamp_us);
    printf("Position:       %.6f rad (%.2f deg)\n", state->position, state->position * 180.0 / M_PI);
    printf("Velocity:       %.6f rad/s\n", state->velocity);
    printf("Torque:         %.6f Nm\n", state->torque);
    printf("Routing:        %s\n", routing_info);
    printf("Struct Size:    %lu bytes\n", sizeof(MotorState));
    printf("═══════════════════════════════════════════════════════════════════\n");
    printf("\n");
}

int create_raw_socket(char *dev, struct sock_fprog *bpf) {
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi, rb, attach_filter;

    bzero(&sll, sizeof(sll));
    bzero(&ifr, sizeof(ifr));

    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd == -1) {
        perror("Failed to create socket");
        return -1;
    }

    strncpy((char *)ifr.ifr_name, dev, IFNAMSIZ);
    ifi = ioctl(fd, SIOCGIFINDEX, &ifr);
    if (ifi == -1) {
        perror("Failed to get interface index");
        close(fd);
        return -1;
    }

    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_family = PF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_pkttype = PACKET_OTHERHOST;  // CRITICAL: Must use OTHERHOST for monitor mode!

    rb = bind(fd, (struct sockaddr *)&sll, sizeof(sll));
    if (rb == -1) {
        perror("Failed to bind socket");
        close(fd);
        return -1;
    }

    // Modest socket buffer increase (like espnow_receiver - works reliably)
    int bufsize = 2 * 1024 * 1024;  // 2 MB buffer (sufficient for 500Hz)
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize));

    // Add socket receive timeout to prevent hanging forever
    struct timeval tv;
    tv.tv_sec = 1;   // 1 second timeout
    tv.tv_usec = 0;
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("Warning: Failed to set socket timeout");
    }

    attach_filter = setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf));
    if (attach_filter == -1) {
        perror("Failed to attach BPF filter");
        close(fd);
        return -1;
    }

    return fd;
}

// Create a raw socket for transmission only (no BPF filter)
int create_tx_socket(char *dev) {
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi, rb;

    bzero(&sll, sizeof(sll));
    bzero(&ifr, sizeof(ifr));

    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd == -1) {
        perror("Failed to create TX socket");
        return -1;
    }

    strncpy((char *)ifr.ifr_name, dev, IFNAMSIZ);
    ifi = ioctl(fd, SIOCGIFINDEX, &ifr);
    if (ifi == -1) {
        perror("Failed to get interface index for TX");
        close(fd);
        return -1;
    }

    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_family = PF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_pkttype = PACKET_HOST;

    rb = bind(fd, (struct sockaddr *)&sll, sizeof(sll));
    if (rb == -1) {
        perror("Failed to bind TX socket");
        close(fd);
        return -1;
    }

    // No BPF filter for TX socket!
    return fd;
}

// Send ESP-NOW command packet using proper 802.11 frame with radiotap header
// Based on: https://github.com/thomasfla/Linux-ESPNOW
int send_motor_command(int tx_sockfd, char *dev, uint8_t *dst_mac, MotorCommand *cmd) {
    uint8_t packet[MAX_PACKET_LEN];
    int packet_len = 0;
    
    // Get interface MAC address (cached would be better, but this works)
    struct ifreq ifr;
    strncpy(ifr.ifr_name, dev, IFNAMSIZ);
    if (ioctl(tx_sockfd, SIOCGIFHWADDR, &ifr) == -1) {
        return -1;
    }
    uint8_t *src_mac = (uint8_t *)ifr.ifr_hwaddr.sa_data;
    
    // Radiotap Header (38 bytes) - REQUIRED for monitor mode transmission
    // Copied from working Linux-ESPNOW example
    uint8_t radiotap_header[] = {
        0x00, 0x00, 0x26, 0x00, 0x2f, 0x40, 0x00, 0xa0, 0x20, 0x08, 0x00, 0xa0, 0x20, 0x08, 0x00, 0x00,
        0xdf, 0x32, 0xfe, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0c, 0x6c, 0x09, 0xc0, 0x00, 0xd3, 0x00,
        0x00, 0x00, 0xd3, 0x00, 0xc7, 0x01
    };
    memcpy(packet, radiotap_header, sizeof(radiotap_header));
    packet_len += sizeof(radiotap_header);
    
    // 802.11 MAC Header (24 bytes) for Action Frame
    packet[packet_len++] = 0xd0;  // Frame Control: type=0 (management), subtype=13 (action)
    packet[packet_len++] = 0x00;  // Frame Control flags
    packet[packet_len++] = 0x3a;  // Duration
    packet[packet_len++] = 0x01;  // Duration
    
    // Address 1: Destination MAC (receiver)
    memcpy(packet + packet_len, dst_mac, 6);
    packet_len += 6;
    
    // Address 2: Source MAC (transmitter)
    memcpy(packet + packet_len, src_mac, 6);
    packet_len += 6;
    
    // Address 3: BSSID (use broadcast for ESP-NOW!)
    uint8_t bssid[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    memcpy(packet + packet_len, bssid, 6);
    packet_len += 6;
    
    // Sequence Control (will be set by hardware)
    packet[packet_len++] = 0x70;
    packet[packet_len++] = 0x51;
    
    // Action Frame Body - ESP-NOW Vendor Specific
    packet[packet_len++] = 0x7f;  // Category: Vendor Specific (127)
    
    // OUI: 0x18fe34 (Espressif)
    packet[packet_len++] = 0x18;
    packet[packet_len++] = 0xfe;
    packet[packet_len++] = 0x34;
    
    // Vendor Specific Content
    packet[packet_len++] = 0xa2;  // ???
    packet[packet_len++] = 0x03;  // ???
    packet[packet_len++] = 0x92;  // ???
    packet[packet_len++] = 0xb0;  // ???
    
    // Element ID for ESP-NOW
    packet[packet_len++] = 0xdd;  // Element ID: Vendor Specific
    packet[packet_len++] = 5 + sizeof(MotorCommand);  // Length: OUI(3) + Type(1) + Version(1) + Data
    
    // OUI again
    packet[packet_len++] = 0x18;
    packet[packet_len++] = 0xfe;
    packet[packet_len++] = 0x34;
    
    // ESP-NOW Type
    packet[packet_len++] = 0x04;  // Type 4 = ESP-NOW data
    packet[packet_len++] = 0x01;  // Version byte (required!)
    
    // Add command payload
    if (packet_len + sizeof(MotorCommand) > MAX_PACKET_LEN) {
        fprintf(stderr, "Error: Packet would exceed MAX_PACKET_LEN\n");
        return -1;
    }
    memcpy(packet + packet_len, cmd, sizeof(MotorCommand));
    packet_len += sizeof(MotorCommand);
    
    // Pad to minimum size if needed (optional, but Linux-ESPNOW example does it)
    while (packet_len < 200 && packet_len < MAX_PACKET_LEN) {
        packet[packet_len++] = 0x00;
    }
    
    // Send packet (no need for sockaddr_ll, just sendto with NULL)
    ssize_t sent = sendto(tx_sockfd, packet, packet_len, 0, NULL, 0);
    
    if (sent < 0) {
        // Don't spam errors for non-fatal issues
        if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
            static int error_count = 0;
            if (error_count++ < 10) {  // Only print first 10 errors
                perror("[TX] sendto failed");
            }
        }
        return -1;
    }
    
    return 0;
}

//=============================================================================
// MOTOR DATA PROCESSING
//=============================================================================

void init_motor_data(MotorData *md) {
    memset(md, 0, sizeof(MotorData));
    kalman_init(&md->kf);
    dobs_init(&md->dobs);
}

void process_motor_packet(MotorData *md, MotorState *state, uint8_t *src_mac, double current_time) {
    pthread_mutex_t *mutex = (state->motor_id == MOTOR_ID_1) ? &motor1_mutex : &motor2_mutex;
    
    // CRITICAL FIX: Calculate RTT BEFORE locking motor mutex to avoid deadlock
    // Deadlock scenario: Control thread holds motor mutex and waits for stats mutex,
    // while RX thread holds stats mutex and waits for motor mutex = DEADLOCK!
    double rtt_ms = 0;
    int have_rtt = 0;
    
    // Lock stats briefly, release immediately (no nested locks!)
    pthread_mutex_lock(&stats_mutex);
    double last_cmd_time = (state->motor_id == MOTOR_ID_1) ? stats.last_command_time_m1 : stats.last_command_time_m2;
    if (last_cmd_time > 0) {
        rtt_ms = (current_time - last_cmd_time) * 1000.0;  // Convert to ms
        if (rtt_ms > 0 && rtt_ms < 100.0) {  // Sanity check (0-100ms)
            have_rtt = 1;
        }
    }
    pthread_mutex_unlock(&stats_mutex);
    
    // NOW lock motor mutex (no nested locks!)
    pthread_mutex_lock(mutex);
    
    // Update raw state
    memcpy(&md->raw_state, state, sizeof(MotorState));
    memcpy(md->src_mac, src_mac, 6);
    md->last_update_time = current_time;
    md->packet_count++;
    md->fresh = 1;
    
    // Check for packet loss
    // ESP32 increments sequence number by 256 each packet (only high byte changes!)
    // This is because seq_num is sent in a way where only the high byte increments
    // Note: Skip the first packet (it initializes last_seq_num)
    if (md->seq_initialized) {
        uint16_t expected = md->last_seq_num + 256;  // ESP32 increments by 256
        if (state->seq_num != expected) {
            // Calculate how many packets were lost (handle wraparound)
            uint32_t diff;
            if (state->seq_num > expected) {
                // Normal case: seq_num ahead of expected
                diff = (state->seq_num - expected) / 256;  // Divide by 256 to get packet count
            } else {
                // Wraparound case: seq_num wrapped around to 0
                diff = ((65536 - expected) + state->seq_num) / 256;
            }
            
            // Sanity check: if diff is huge, probably a bug - cap at 1000 lost packets
            if (diff > 0 && diff < 1000) {
                md->packets_lost += diff;
                
                // Debug: Print first 10 packet losses to help diagnose issues
                static int loss_debug_count = 0;
                if (loss_debug_count < 10) {
                    printf("[PKT LOSS DEBUG] Motor %d: expected=%u, got=%u, diff=%u packets, total_lost=%lu\n",
                           state->motor_id, expected, state->seq_num, diff, md->packets_lost);
                    loss_debug_count++;
                }
            } else if (diff >= 1000) {
                // Huge diff - probably a bug or ESP32 restarted
                printf("[PKT LOSS WARNING] Motor %d: Huge diff detected! expected=%u, got=%u, diff=%u (ignoring)\n",
                       state->motor_id, expected, state->seq_num, diff);
            }
        }
    } else {
        // First packet - just initialize
        md->seq_initialized = 1;
        printf("[PKT LOSS DEBUG] Motor %d: First packet, seq_num=%u (initialized)\n", 
               state->motor_id, state->seq_num);
    }
    md->last_seq_num = state->seq_num;
    
    // Kalman filter update
    double dt = (md->packet_count > 1) ? 0.004 : 0.001;  // ~250Hz RX rate
    
    // Store predicted position before update (for innovation tracking)
    double predicted_position = md->kf.x[0];
    
    kalman_predict(&md->kf, dt);
    kalman_update(&md->kf, state->position, state->velocity);
    md->filtered_position = md->kf.x[0];
    md->filtered_velocity = md->kf.x[1];
    
    // Track Kalman innovation (calculate while holding motor mutex, update stats later)
    double innovation = 0;
    int have_innovation = 0;
    if (md->kf.initialized) {
        innovation = fabs(angle_diff(state->position, predicted_position));
        have_innovation = 1;
    }
    
    // Disturbance observer update
    dobs_estimate(&md->dobs, md->filtered_velocity, md->last_commanded_torque, state->timestamp_us);
    
    // Contact detection
    // (Will be used in control loop)
    
    // CRITICAL: Release motor mutex BEFORE locking stats mutex!
    pthread_mutex_unlock(mutex);
    
    // Update RTT statistics (AFTER releasing motor mutex to avoid deadlock)
    if (have_rtt) {
        pthread_mutex_lock(&stats_mutex);
        stats.rtt_sum_ms += rtt_ms;
        stats.rtt_count++;
        if (stats.rtt_count == 1 || rtt_ms < stats.rtt_min_ms) stats.rtt_min_ms = rtt_ms;
        if (stats.rtt_count == 1 || rtt_ms > stats.rtt_max_ms) stats.rtt_max_ms = rtt_ms;
        pthread_mutex_unlock(&stats_mutex);
    }
    
    // Update Kalman innovation statistics (AFTER releasing motor mutex to avoid deadlock)
    if (have_innovation) {
        pthread_mutex_lock(&stats_mutex);
        if (state->motor_id == MOTOR_ID_1) {
            stats.kalman_innovation_sum_m1 += innovation;
            stats.kalman_update_count_m1++;
        } else {
            stats.kalman_innovation_sum_m2 += innovation;
            stats.kalman_update_count_m2++;
        }
        pthread_mutex_unlock(&stats_mutex);
    }
}

//=============================================================================
// RX THREAD
//=============================================================================

void *rx_thread_func(void *arg) {
    (void)arg;
    
    // Pin to CPU 0 with highest real-time priority (99)
    set_thread_affinity_and_priority(0, 99);
    
    uint8_t buffer[MAX_PACKET_LEN];
    MotorState state;
    uint8_t src_mac[6];
    
    printf("[RX Thread] Started\n");
    
    while (running) {
        ssize_t len = recvfrom(sockfd, buffer, MAX_PACKET_LEN, 0, NULL, NULL);
        
        if (len < 0) {
            // Don't exit on non-fatal errors (EINTR, EAGAIN, etc.)
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;  // Retry on interrupt or temporary unavailability
            }
            // Only exit on fatal errors
            if (running) {
                perror("[RX Thread] Fatal recvfrom error");
                running = 0;  // Signal other threads to stop
            }
            break;
        }
        
        // Ignore packets that are too small
        // if (len < 50) {
        //     continue;
        // }
        
        // EARLY MAC FILTERING: Extract source MAC and check if it's from our WiFi dongle
        // This saves CPU by not parsing our own transmitted packets at all
        int radiotap_len = buffer[2] | (buffer[3] << 8);
        if (radiotap_len > 0 && radiotap_len < len - 50) {
            uint8_t quick_src_mac[6];
            extract_mac(buffer, radiotap_len, quick_src_mac);
            
            // Ignore packets from our own WiFi dongle (we sent these)
            if (mac_equals(quick_src_mac, PC_WIFI_MAC)) {
                continue;  // Skip parsing entirely - this is our own packet
            }
        }
        
        // Parse packet
        int result = parse_espnow_data(buffer, len, &state, src_mac);
        
        if (result == 0) {
            pthread_mutex_lock(&stats_mutex);
            uint64_t pkt_num = ++stats.total_packets_rx;
            pthread_mutex_unlock(&stats_mutex);
            
            double current_time = get_time_seconds();
            
            // Debug: Print detailed packet info every N packets
#if DEBUG_PACKET_DETAIL
            if (pkt_num % DEBUG_PACKET_INTERVAL == 0) {
                // Determine routing based on MAC address
                char routing_info[128] = "Unknown";
                
                if (mac_equals(src_mac, MOTOR1_MAC)) {
                    snprintf(routing_info, sizeof(routing_info), "Motor 1 (MAC: A8:42:E3:CA:2D:E4)");
                } else if (mac_equals(src_mac, MOTOR2_MAC)) {
                    snprintf(routing_info, sizeof(routing_info), "Motor 2 (MAC: AC:67:B2:2A:7A:40)");
                } else {
                    snprintf(routing_info, sizeof(routing_info), "⚠️  DROPPED (not in whitelist)");
                }
                
                debug_print_packet(pkt_num, &state, src_mac, routing_info);
            }
#endif
            
            // Route based on MAC address (strict whitelist)
            // Motor 1: A8:42:E3:CA:2D:E4
            // Motor 2: AC:67:B2:2A:7A:40
            int routed = 0;
            
            // Check if this is Motor 1 by MAC address (A8:...)
            if (mac_equals(src_mac, MOTOR1_MAC)) {
                process_motor_packet(&motor1_data, &state, src_mac, current_time);
                routed = 1;
                pthread_mutex_lock(&stats_mutex);
                stats.packets_routed_m1++;
                pthread_mutex_unlock(&stats_mutex);
            }
            // Check if this is Motor 2 by MAC address (AC:...)
            else if (mac_equals(src_mac, MOTOR2_MAC)) {
                process_motor_packet(&motor2_data, &state, src_mac, current_time);
                routed = 1;
                pthread_mutex_lock(&stats_mutex);
                stats.packets_routed_m2++;
                pthread_mutex_unlock(&stats_mutex);
            }
            
            // Drop packets from unknown MAC addresses
            if (!routed) {
                pthread_mutex_lock(&stats_mutex);
                uint64_t unknown_count = ++stats.packets_unknown_motor;
                pthread_mutex_unlock(&stats_mutex);
                
                // Print warning for first few unknown MACs (to help debug)
                if (unknown_count <= 10) {
                    printf("[RX] ⚠️  Packet from unknown MAC (dropped): ");
                    print_mac(src_mac);
                    printf(" (motor_id=%d)\n", state.motor_id);
                }
            }
        } else {
            pthread_mutex_lock(&stats_mutex);
            stats.parse_errors++;
            pthread_mutex_unlock(&stats_mutex);
        }
    }
    
    printf("[RX Thread] Stopped\n");
    return NULL;
}

//=============================================================================
// CONTROL THREAD
//=============================================================================

void *control_thread_func(void *arg) {
    char *dev = (char *)arg;
    
    // Pin to CPU 1 with high real-time priority (90)
    set_thread_affinity_and_priority(1, 90);
    
    struct timespec loop_interval;
    loop_interval.tv_sec = 0;
    loop_interval.tv_nsec = (1000000000LL / CONTROL_LOOP_HZ);
    
    struct timespec next_wakeup;
    clock_gettime(CLOCK_MONOTONIC, &next_wakeup);
    
    printf("[Control Thread] Started at %d Hz\n", CONTROL_LOOP_HZ);
    
    int consecutive_errors = 0;  // Track consecutive send failures
    
    while (running) {
        iteration_count++;
        double current_time = get_time_seconds();
        
        // Lock both motors
        pthread_mutex_lock(&motor1_mutex);
        pthread_mutex_lock(&motor2_mutex);
        
        // Check if we have fresh data
        int motor1_fresh = motor1_data.fresh;
        int motor2_fresh = motor2_data.fresh;
        
        // Debug: Print control loop status every 250 iterations (1 second)
        if (iteration_count % 250 == 0) {
            printf("[Control] Iter:%d M1_fresh:%d M2_fresh:%d M1_pkts:%lu M2_pkts:%lu\n",
                iteration_count, motor1_fresh, motor2_fresh,
                motor1_data.packet_count, motor2_data.packet_count);
        }
        
        if (motor1_fresh && motor2_fresh) {
            // BILATERAL MODE: Both motors active
            // Get filtered states
            double m1_pos = motor1_data.filtered_position;
            double m1_vel = motor1_data.filtered_velocity;
            double m1_dist = motor1_data.dobs.disturbance;
            
            double m2_pos = motor2_data.filtered_position;
            double m2_vel = motor2_data.filtered_velocity;
            double m2_dist = motor2_data.dobs.disturbance;
            
            // Calculate errors for statistics and logging
            double pos_error_1to2 = angle_diff(m1_pos, m2_pos);
            double vel_error_1to2 = m1_vel - m2_vel;
            
            // Compute control commands using linear impedance control
            double torque1 = linear_impedance_control(
                m2_pos, m2_vel,  // Leader (motor 2)
                m1_pos, m1_vel,  // Follower (motor 1)
                m1_dist
            );
            
            double torque2 = linear_impedance_control(
                m1_pos, m1_vel,  // Leader (motor 1)
                m2_pos, m2_vel,  // Follower (motor 2)
                m2_dist
            );
            
            // Store commanded torques for disturbance observer
            motor1_data.last_commanded_torque = torque1;
            motor2_data.last_commanded_torque = torque2;
            
            // Mark data as used
            motor1_data.fresh = 0;
            motor2_data.fresh = 0;
            
            pthread_mutex_unlock(&motor2_mutex);
            pthread_mutex_unlock(&motor1_mutex);
            
            // Record command send time for RTT calculation
            double cmd_send_time = get_time_seconds();
            pthread_mutex_lock(&stats_mutex);
            stats.last_command_time_m1 = cmd_send_time;
            stats.last_command_time_m2 = cmd_send_time;
            pthread_mutex_unlock(&stats_mutex);
            
            // Send commands (match Python: msg1 = STRUCT_PACK(1, 0, m1_pos, m1_vel, torque1, float(send_time), 0.0))
            MotorCommand cmd1 = {
                .motor_id = MOTOR_ID_1,
                .padding1 = 0,
                .padding2 = 0,
                .padding3 = 0,
                .position = (float)m1_pos,
                .velocity = (float)m1_vel,
                .torque = (float)torque1,
                .timestamp = (float)get_time_us(),  // Microseconds (like Python send_time)
                .reserved = 0.0f
            };
            
            MotorCommand cmd2 = {
                .motor_id = MOTOR_ID_2,
                .padding1 = 0,
                .padding2 = 0,
                .padding3 = 0,
                .position = (float)m2_pos,
                .velocity = (float)m2_vel,
                .torque = (float)torque2,
                .timestamp = (float)get_time_us(),
                .reserved = 0.0f
            };
            
            // Send commands using configured MAC addresses
            int result1 = send_motor_command(tx_sockfd, dev, MOTOR1_MAC, &cmd1);
            int result2 = send_motor_command(tx_sockfd, dev, MOTOR2_MAC, &cmd2);
            
            // Track consecutive errors to detect total failure
            if (result1 != 0 || result2 != 0) {
                consecutive_errors++;
                if (consecutive_errors > 100) {
                    fprintf(stderr, "[Control] ❌ 100 consecutive send failures - network may be down\n");
                    // Don't exit, just reset counter and keep trying
                    consecutive_errors = 0;
                }
            } else {
                consecutive_errors = 0;  // Reset on success
            }
            
            pthread_mutex_lock(&stats_mutex);
            stats.commands_sent += 2;
            if (result1 != 0 || result2 != 0) stats.commands_failed++;
            
            // Update statistics
            stats.position_error_sum += fabs(pos_error_1to2);
            stats.position_error_count++;
            stats.velocity_error_sum += fabs(vel_error_1to2);
            stats.velocity_error_count++;
            pthread_mutex_unlock(&stats_mutex);
            
            // Log to CSV
            if (log_file && iteration_count % 10 == 0) {  // Log every 10th iteration
                fprintf(log_file, "%d,%.6f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n",
                    iteration_count, current_time,
                    m1_pos, m1_vel, torque1, m1_dist,
                    m2_pos, m2_vel, torque2, m2_dist,
                    pos_error_1to2, vel_error_1to2
                );
            }
        } else if (motor1_fresh || motor2_fresh) {
            // SINGLE-MOTOR MODE: Keep motors alive with heartbeat commands
            // This prevents ESP32 from entering power-save and keeps WiFi active
            
            if (motor1_fresh) {
                // Note: position/velocity not used in heartbeat mode, but keep for future
                motor1_data.last_commanded_torque = 0.0;  // Idle torque
                motor1_data.fresh = 0;
                
                pthread_mutex_unlock(&motor2_mutex);
                pthread_mutex_unlock(&motor1_mutex);
                
                // Send low-torque command to motor 1 (heartbeat)
                MotorCommand cmd1 = {
                    .motor_id = MOTOR_ID_1,
                    .padding1 = 0,
                    .padding2 = 0,
                    .padding3 = 0,
                    .position = (float)motor1_data.filtered_position,
                    .velocity = (float)motor1_data.filtered_velocity,
                    .torque = 0.0f,
                    .timestamp = (float)get_time_us(),
                    .reserved = 0.0f
                };
                
                send_motor_command(tx_sockfd, dev, MOTOR1_MAC, &cmd1);
                
                pthread_mutex_lock(&stats_mutex);
                stats.commands_sent++;
                pthread_mutex_unlock(&stats_mutex);
            } else {
                pthread_mutex_unlock(&motor2_mutex);
                pthread_mutex_unlock(&motor1_mutex);
            }
        } else {
            pthread_mutex_unlock(&motor2_mutex);
            pthread_mutex_unlock(&motor1_mutex);
        }
        
        // Sleep until next iteration
        next_wakeup.tv_nsec += loop_interval.tv_nsec;
        if (next_wakeup.tv_nsec >= 1000000000LL) {
            next_wakeup.tv_sec++;
            next_wakeup.tv_nsec -= 1000000000LL;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, NULL);
    }
    
    printf("[Control Thread] Stopped\n");
    return NULL;
}

//=============================================================================
// STATUS THREAD
//=============================================================================

void *status_thread_func(void *arg) {
    (void)arg;
    
    // Pin to CPU 2 with lower priority (50) - status is non-critical
    set_thread_affinity_and_priority(2, 50);
    
    while (running) {
        sleep(1);
        
        double current_time = get_time_seconds();
        double elapsed = current_time - stats.start_time;
        
        pthread_mutex_lock(&stats_mutex);
        pthread_mutex_lock(&motor1_mutex);
        pthread_mutex_lock(&motor2_mutex);
        
        double avg_pos_error = (stats.position_error_count > 0) ? 
            (stats.position_error_sum / stats.position_error_count) : 0.0;
        double avg_vel_error = (stats.velocity_error_count > 0) ?
            (stats.velocity_error_sum / stats.velocity_error_count) : 0.0;
        
        // Calculate RTT statistics
        double avg_rtt_ms = (stats.rtt_count > 0) ? (stats.rtt_sum_ms / stats.rtt_count) : 0.0;
        
        // Calculate Kalman innovation (measure of filtering effectiveness)
        double avg_kalman_innovation_m1 = (stats.kalman_update_count_m1 > 0) ?
            (stats.kalman_innovation_sum_m1 / stats.kalman_update_count_m1) : 0.0;
        double avg_kalman_innovation_m2 = (stats.kalman_update_count_m2 > 0) ?
            (stats.kalman_innovation_sum_m2 / stats.kalman_update_count_m2) : 0.0;
        
        // Standard status line with RTT
        printf("[%.0f] RX: %lu (M1:%lu M2:%lu) TX: %lu Errors: %lu PosErr: %.4f rad VelErr: %.4f rad/s RTT: %.2f ms\n",
            elapsed,
            stats.total_packets_rx,
            motor1_data.packet_count,
            motor2_data.packet_count,
            stats.commands_sent,
            stats.parse_errors,
            avg_pos_error,
            avg_vel_error,
            avg_rtt_ms
        );
        
#if DEBUG_QUEUE_STATUS
        // Detailed status every 5 seconds
        static int status_count = 0;
        if (++status_count % 5 == 0) {
            printf("\n");
            printf("┌─────────────────────────────────────────────────────────────────┐\n");
            printf("│ SYSTEM STATUS (detailed)                                        │\n");
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Packet Flow:                                                    │\n");
            printf("│   Total RX:        %8lu packets                               │\n", stats.total_packets_rx);
            printf("│   Routed to M1:    %8lu (%.1f%%)                             │\n", 
                   stats.packets_routed_m1,
                   stats.total_packets_rx > 0 ? 100.0 * stats.packets_routed_m1 / stats.total_packets_rx : 0.0);
            printf("│   Routed to M2:    %8lu (%.1f%%)                             │\n",
                   stats.packets_routed_m2,
                   stats.total_packets_rx > 0 ? 100.0 * stats.packets_routed_m2 / stats.total_packets_rx : 0.0);
            printf("│   Unknown Motor:   %8lu                                       │\n", stats.packets_unknown_motor);
            printf("│   Parse Errors:    %8lu                                       │\n", stats.parse_errors);
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Motor 1:                                                        │\n");
            printf("│   Packets:         %8lu                                       │\n", motor1_data.packet_count);
            printf("│   Lost:            %8lu                                       │\n", motor1_data.packets_lost);
            printf("│   Fresh:           %8s                                        │\n", motor1_data.fresh ? "YES" : "NO");
            printf("│   Last Update:     %.3f sec ago                                │\n",
                   current_time - motor1_data.last_update_time);
            printf("│   Position:        %.4f rad (%.2f deg)                         │\n",
                   motor1_data.filtered_position,
                   motor1_data.filtered_position * 180.0 / M_PI);
            printf("│   Velocity:        %.4f rad/s                                  │\n", motor1_data.filtered_velocity);
            printf("│   Disturbance:     %.4f Nm                                     │\n", motor1_data.dobs.disturbance);
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Motor 2:                                                        │\n");
            printf("│   Packets:         %8lu                                       │\n", motor2_data.packet_count);
            printf("│   Lost:            %8lu                                       │\n", motor2_data.packets_lost);
            printf("│   Fresh:           %8s                                        │\n", motor2_data.fresh ? "YES" : "NO");
            printf("│   Last Update:     %.3f sec ago                                │\n",
                   current_time - motor2_data.last_update_time);
            printf("│   Position:        %.4f rad (%.2f deg)                         │\n",
                   motor2_data.filtered_position,
                   motor2_data.filtered_position * 180.0 / M_PI);
            printf("│   Velocity:        %.4f rad/s                                  │\n", motor2_data.filtered_velocity);
            printf("│   Disturbance:     %.4f Nm                                     │\n", motor2_data.dobs.disturbance);
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Control & Performance:                                          │\n");
            printf("│   Commands Sent:   %8lu                                       │\n", stats.commands_sent);
            printf("│   Failed:          %8lu                                       │\n", stats.commands_failed);
            printf("│   Avg Pos Error:   %.6f rad                                    │\n", avg_pos_error);
            printf("│   Avg Vel Error:   %.6f rad/s                                  │\n", avg_vel_error);
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Round-Trip Time (RTT):                                          │\n");
            if (stats.rtt_count > 0) {
                printf("│   Average RTT:     %.3f ms                                     │\n", avg_rtt_ms);
                printf("│   Min RTT:         %.3f ms                                     │\n", stats.rtt_min_ms);
                printf("│   Max RTT:         %.3f ms                                     │\n", stats.rtt_max_ms);
                printf("│   Samples:         %8lu                                       │\n", stats.rtt_count);
            } else {
                printf("│   No RTT data yet (waiting for command responses)              │\n");
            }
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Kalman Filter Performance:                                      │\n");
            printf("│   M1 Innovation:   %.6f rad (avg prediction error)            │\n", avg_kalman_innovation_m1);
            printf("│   M1 Raw Pos:      %.4f rad                                    │\n", motor1_data.raw_state.position);
            printf("│   M1 Filtered:     %.4f rad                                    │\n", motor1_data.filtered_position);
            printf("│   M1 Difference:   %.6f rad                                    │\n", 
                   fabs(angle_diff(motor1_data.filtered_position, motor1_data.raw_state.position)));
            printf("│   M2 Innovation:   %.6f rad (avg prediction error)            │\n", avg_kalman_innovation_m2);
            printf("│   M2 Raw Pos:      %.4f rad                                    │\n", motor2_data.raw_state.position);
            printf("│   M2 Filtered:     %.4f rad                                    │\n", motor2_data.filtered_position);
            printf("│   M2 Difference:   %.6f rad                                    │\n",
                   fabs(angle_diff(motor2_data.filtered_position, motor2_data.raw_state.position)));
            printf("└─────────────────────────────────────────────────────────────────┘\n");
            printf("\n");
        }
#endif
        
        pthread_mutex_unlock(&motor2_mutex);
        pthread_mutex_unlock(&motor1_mutex);
        pthread_mutex_unlock(&stats_mutex);
    }
    
    return NULL;
}

//=============================================================================
// MAIN
//=============================================================================

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <interface>\n", argv[0]);
        fprintf(stderr, "Example: sudo %s wlp1s0\n", argv[0]);
        return 1;
    }
    
    char *interface = argv[1];
    
    printf("======================================================================\n");
    printf("Full C Bilateral Teleoperation Control\n");
    printf("======================================================================\n");
    printf("Interface: %s\n", interface);
    printf("Control Rate: %d Hz\n", CONTROL_LOOP_HZ);
    printf("Features: Kalman Filter, Disturbance Observer, Linear Impedance Control\n");
    printf("======================================================================\n\n");
    
    // Print MAC configuration
    printf("Motor Configuration (STRICT MAC WHITELIST):\n");
    printf("  Motor 1 MAC: ");
    print_mac(MOTOR1_MAC);
    printf(" ✅\n");
    
    printf("  Motor 2 MAC: ");
    print_mac(MOTOR2_MAC);
    printf(" ✅\n");
    
    printf("  PC WiFi MAC: ");
    print_mac(PC_WIFI_MAC);
    printf(" 🚫 (ignored - our own packets)\n");
    
    printf("  Filtering: STRICT - Only whitelisted MACs processed\n");
    printf("  ⚠️  Packets from other sources will be DROPPED\n");
    printf("\n");
    printf("💡 To find ESP32 MAC addresses, run:\n");
    printf("   sudo python3 diagnose_espnow_packets.py %s\n", interface);
    printf("   Then update MOTOR1_MAC and MOTOR2_MAC in the code.\n");
    printf("======================================================================\n\n");
    fflush(stdout);  // Ensure output is visible
    
    // Initialize
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    signal(SIGPIPE, SIG_IGN);  // Ignore broken pipe errors
    signal(SIGHUP, signal_handler);
    
    init_motor_data(&motor1_data);
    init_motor_data(&motor2_data);
    memset(&stats, 0, sizeof(stats));
    stats.start_time = get_time_seconds();
    
    // Initialize RTT stats to avoid undefined behavior
    stats.rtt_min_ms = 999999.0;
    stats.rtt_max_ms = 0.0;
    
    // Create data directory if it doesn't exist
    int mkdir_result = system("mkdir -p data");
    if (mkdir_result != 0) {
        printf("⚠️  Warning: Could not create data directory\n");
    }
    
    // Open log file in data directory
    time_t now = time(NULL);
    char log_filename[512];
    strftime(log_filename, sizeof(log_filename), "data/bilateral_log_%Y%m%d_%H%M%S.csv", localtime(&now));
    log_file = fopen(log_filename, "w");
    if (log_file) {
        fprintf(log_file, "iteration,time,m1_pos,m1_vel,torque1,dist1,m2_pos,m2_vel,torque2,dist2,pos_err,vel_err\n");
        printf("✅ Logging to: %s\n\n", log_filename);
    } else {
        printf("⚠️  Failed to open log file\n\n");
    }
    
    // Create sockets: RX with BPF filter, TX without filter
    struct sock_fprog bpf = {
        .len = FILTER_LENGTH,
        .filter = bpfcode,
    };
    
    sockfd = create_raw_socket(interface, &bpf);
    if (sockfd < 0) {
        fprintf(stderr, "❌ Failed to create RX socket\n");
        return 1;
    }
    printf("✅ RX socket created with BPF filter\n");
    
    tx_sockfd = create_tx_socket(interface);
    if (tx_sockfd < 0) {
        fprintf(stderr, "❌ Failed to create TX socket\n");
        close(sockfd);
        return 1;
    }
    printf("✅ TX socket created (no filter)\n\n");
    
    // Start threads
    pthread_t rx_thread, control_thread, status_thread;
    
    if (pthread_create(&rx_thread, NULL, rx_thread_func, NULL) != 0) {
        fprintf(stderr, "Failed to create RX thread\n");
        close(sockfd);
        return 1;
    }
    
    if (pthread_create(&control_thread, NULL, control_thread_func, interface) != 0) {
        fprintf(stderr, "Failed to create control thread\n");
        running = 0;
        pthread_join(rx_thread, NULL);
        close(sockfd);
        return 1;
    }
    
    if (pthread_create(&status_thread, NULL, status_thread_func, NULL) != 0) {
        fprintf(stderr, "Failed to create status thread\n");
        running = 0;
        pthread_join(rx_thread, NULL);
        pthread_join(control_thread, NULL);
        close(sockfd);
        return 1;
    }
    
    printf("✅ All threads started\n\n");
    printf("✅ System ready. Press Ctrl+C to stop.\n\n");
    fflush(stdout);  // Ensure output is visible
    
    // Wait for threads
    pthread_join(rx_thread, NULL);
    pthread_join(control_thread, NULL);
    pthread_join(status_thread, NULL);
    
    // Cleanup
    printf("\n[Main] Shutting down...\n");
    
    if (log_file) {
        fclose(log_file);
        printf("✅ Log file closed\n");
    }
    
    close(sockfd);
    close(tx_sockfd);
    printf("✅ Sockets closed\n");
    
    printf("\n[Stats] Total:\n");
    printf("  RX: %lu packets\n", stats.total_packets_rx);
    printf("  TX: %lu commands\n", stats.commands_sent);
    printf("  Parse Errors: %lu\n", stats.parse_errors);
    printf("  Motor 1: %lu packets (Lost: %lu)\n", motor1_data.packet_count, motor1_data.packets_lost);
    printf("  Motor 2: %lu packets (Lost: %lu)\n", motor2_data.packet_count, motor2_data.packets_lost);
    
    printf("\n✅ Shutdown complete\n");
    
    return 0;
}
