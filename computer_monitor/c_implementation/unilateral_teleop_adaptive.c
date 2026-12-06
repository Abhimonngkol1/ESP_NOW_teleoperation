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
#include <fcntl.h>  // For O_NONBLOCK

// Network headers
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>
// Note: PACKET_STATISTICS is defined in linux/if_packet.h (value = 6)

// Extended Kalman Filter for 2-DOF arm
#include "ekf_2dof_arm.h"

//=============================================================================
// CONFIGURATION
//=============================================================================

#define MAX_PACKET_LEN 1000
#define CONTROL_LOOP_HZ 250       // Control loop frequency (500 Hz)
#define PRINT_INTERVAL_SEC 5.0      // Status update interval
#define MAX_HISTORY_SIZE 1000       // History buffer for smoothing

// Debug settings (DISABLED for performance)
#define DEBUG_PACKET_DETAIL 0       // Show detailed packet info every N packets
#define DEBUG_PACKET_INTERVAL 500   // Show details every 500 packets
#define DEBUG_QUEUE_STATUS 0        // Show queue/threading status
#define DEBUG_PARSE_ERRORS 0        // Show parse error details

// Motor IDs (from ESP32)
#define MOTOR_ID_1 1
#define MOTOR_ID_2 2

// âš ï¸  UNILATERAL MODE: Motor 2 (master) is VIRTUAL - fixed at position=0, velocity=0
// Motor 1 (follower) tracks this virtual setpoint using impedance control
// This simulates bilateral control with one side fixed at origin

// Control parameters (Linear impedance control)
#define KP 8.0                      // Proportional gain (constant)
#define KD 0.5                      // Derivative gain (constant)
#define DAMPING 0.1                 // Damping coefficient
#define TORQUE_CLAMP 2.0            // Max torque (Nm)

// Kalman filter parameters
#define PROCESS_NOISE 0.01
#define MEASUREMENT_NOISE 0.1

// Disturbance observer
#define MOTOR_INERTIA 0.01          // GM8018 rotor inertia (kgâ‹…mÂ²)
#define DISTURBANCE_HISTORY_SIZE 10 // Moving average window

// Math constants (in case not defined)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ESP32 addresses - CONFIGURED WITH YOUR ACTUAL ESP32 MAC ADDRESSES!
// Motor 1 MAC: A8:42:E3:CA:2D:E4 (verified from espnow_receiver output)
// Motor 2 MAC: AC:67:B2:2A:7A:40 (verified from espnow_receiver output)
//
// âš ï¸  STRICT MAC WHITELIST FILTERING âš ï¸
// Only packets from these MAC addresses will be processed.
// All other ESP32s (even with correct motor_id) will be ignored.
// This prevents interference from nearby ESP32 devices.
//
static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};  // Motor 1 âœ…
static uint8_t MOTOR2_MAC[6] = {0x08, 0xD1, 0xF9, 0x26, 0x64, 0x2C};  // Motor 2 âœ…

// WiFi dongle MAC (ignore our own transmitted packets - don't waste CPU parsing them)
static uint8_t PC_WIFI_MAC[6] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};  // PC WiFi dongle ðŸš«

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

// Motor state from ESP32 - MATCHES ESP32 FIRMWARE STRUCT!
// ESP-NOW adds 1-byte header (0x01) BEFORE our data, but we skip it in parse_espnow_data
// 
// ESP32 sends (20 bytes):
// Byte 0: motor_id
// Byte 1-2: seq_num (little endian, increments HIGH byte)
// Byte 3: padding
// Byte 4-7: timestamp_us (microseconds since boot, little endian)
// Byte 8-11: position (float, rad)
// Byte 12-15: velocity (float, rad/s)
// Byte 16-19: torque (float, Nâ‹…m)
//
// ESP-NOW protocol wraps this with:
// - 1 byte header (0x01) at start â†’ We skip this with data_offset + 1
// - 4 bytes CRC/checksum at end â†’ We ignore this
// Total packet: 25 bytes (1 header + 20 data + 4 CRC)
typedef struct __attribute__((packed)) {
    uint8_t motor_id;      // Offset 0 (1 byte) - Motor ID (1 or 2)
    uint16_t seq_num;      // Offset 1-2 (2 bytes, little endian) - Sequence number
    uint8_t padding;       // Offset 3 (1 byte) - Padding/alignment
    uint32_t timestamp_us; // Offset 4-7 (4 bytes, little endian) - Microseconds since boot
    float position;        // Offset 8-11 (4 bytes, rad) - Position
    float velocity;        // Offset 12-15 (4 bytes, rad/s) - Velocity
    float torque;          // Offset 16-19 (4 bytes, Nâ‹…m) - Torque
} MotorState;  // Total: 20 bytes (MATCHES ESP32 FIRMWARE Dec 12, 2025)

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

// Legacy Kalman filter (REPLACED by EKF - kept for compatibility)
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

// Motor data with Extended Kalman Filter and disturbance observer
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
    
    // Extended Kalman filtered state (6D: [θ1, ω1, θ2, ω2, x_ee, y_ee])
    EKF_2DOF ekf;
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
    
    // RTT (Round-Trip Time) tracking - per motor
    double rtt_sum_ms_m1;           // Sum of RTT for Motor1 (ms)
    double rtt_sum_ms_m2;           // Sum of RTT for Motor2 (ms)
    uint64_t rtt_count_m1;          // Number of RTT measurements for M1
    uint64_t rtt_count_m2;          // Number of RTT measurements for M2
    double rtt_min_ms;              // Minimum RTT seen (any motor)
    double rtt_max_ms;              // Maximum RTT seen (any motor)
    
    // Bilateral delay tracking (cross-motor force reflection)
    double bilateral_delay_sum_ms;  // Motor1â†’Motor2 delay (state RX to cmd applied)
    uint64_t bilateral_delay_count;
    
    double last_command_time_m1;    // Timestamp when last command sent to M1
    double last_command_time_m2;    // Timestamp when last command sent to M2
    double last_state_time_m1;      // Timestamp when last state received from M1
    double last_state_time_m2;      // Timestamp when last state received from M2
    
    // Kalman filter performance tracking
    double kalman_innovation_sum_m1;  // Sum of position innovations (raw - predicted)
    double kalman_innovation_sum_m2;
    uint64_t kalman_update_count_m1;
    uint64_t kalman_update_count_m2;
    
    // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
    // PACKET FLOW DIAGNOSTICS - Track packet loss at each stage
    // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
    uint64_t stage1_raw_packets;        // Stage 1: Raw packets from recvfrom
    uint64_t stage2_parsed_ok;          // Stage 2: Successfully parsed packets
    uint64_t stage3_routed_ok;          // Stage 3: Successfully routed to motor
    uint64_t stage4_control_processed;  // Stage 4: Processed by control loop
    uint64_t stage5_commands_sent;      // Stage 5: Commands transmitted
    
    // Stage-specific error tracking
    uint64_t stage_too_small;           // Filtered: packet too small
    uint64_t stage_own_packet;          // Filtered: our own TX packet
    uint64_t stage_parse_fail;          // Failed to parse struct
    uint64_t stage_route_fail;          // Failed to route (unknown MAC)
    
    // Control loop synchronization tracking
    uint64_t control_both_fresh;        // Both motors had fresh data
    uint64_t control_async;             // Only one motor had fresh data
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
static int iteration_count = 0;
static uint8_t cached_src_mac[6];  // Cached interface MAC (initialized once at startup)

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
        if (sockfd >= 0) close(sockfd);
        if (tx_sockfd >= 0) close(tx_sockfd);
        exit(1);
    } else {
        // Hard exit on third signal
        exit(1);
    }
}

// Wrap angle to [0, 2Ï€)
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

// Set thread CPU affinity and priority (silent for performance)
void set_thread_affinity_and_priority(int cpu_core, int priority) {
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(cpu_core, &cpuset);
    
    pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
    
    if (priority > 0) {
        struct sched_param param;
        param.sched_priority = priority;
        pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
    }
}

//=============================================================================
// EXTENDED KALMAN FILTER WRAPPER (Uses ekf_2dof_arm library)
// Maintains API compatibility with old linear KF for easy migration
//=============================================================================

// Legacy wrapper for compatibility - use EKF internally
void kalman_init(KalmanFilter *kf) {
    // This function is deprecated - use motor_init_ekf() instead
    memset(kf, 0, sizeof(KalmanFilter));
    kf->P[0][0] = 1.0;
    kf->P[1][1] = 1.0;
    kf->Q[0][0] = PROCESS_NOISE;
    kf->Q[1][1] = PROCESS_NOISE;
    kf->R[0][0] = MEASUREMENT_NOISE;
    kf->R[1][1] = MEASUREMENT_NOISE;
    kf->H[0][0] = 1.0;
    kf->H[1][1] = 1.0;
    kf->initialized = 0;
    kf->last_dt = 0.001;
}

void kalman_predict(KalmanFilter *kf, double dt) {
    // Deprecated - kept for compatibility only
    if (!kf->initialized || dt <= 0 || dt > 0.1) return;
    kf->last_dt = dt;
    kf->F[0][0] = 1.0;
    kf->F[0][1] = dt;
    kf->F[1][0] = 0.0;
    kf->F[1][1] = 1.0;
    double x_new[2];
    x_new[0] = kf->F[0][0] * kf->x[0] + kf->F[0][1] * kf->x[1];
    x_new[1] = kf->F[1][0] * kf->x[0] + kf->F[1][1] * kf->x[1];
    x_new[0] = wrap_angle(x_new[0]);
    kf->x[0] = x_new[0];
    kf->x[1] = x_new[1];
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
    // Deprecated - kept for compatibility only
    if (!kf->initialized) {
        kf->x[0] = position;
        kf->x[1] = velocity;
        kf->initialized = 1;
        return;
    }
    double pos_diff = angle_diff(position, kf->x[0]);
    double z[2] = {kf->x[0] + pos_diff, velocity};
    double y[2];
    y[0] = z[0] - (kf->H[0][0] * kf->x[0] + kf->H[0][1] * kf->x[1]);
    y[1] = z[1] - (kf->H[1][0] * kf->x[0] + kf->H[1][1] * kf->x[1]);
    double S[2][2];
    S[0][0] = kf->H[0][0] * (kf->H[0][0] * kf->P[0][0] + kf->H[0][1] * kf->P[1][0]) +
              kf->H[0][1] * (kf->H[0][0] * kf->P[0][1] + kf->H[0][1] * kf->P[1][1]) + kf->R[0][0];
    S[0][1] = kf->H[0][0] * (kf->H[1][0] * kf->P[0][0] + kf->H[1][1] * kf->P[1][0]) +
              kf->H[0][1] * (kf->H[1][0] * kf->P[0][1] + kf->H[1][1] * kf->P[1][1]);
    S[1][0] = kf->H[1][0] * (kf->H[0][0] * kf->P[0][0] + kf->H[0][1] * kf->P[1][0]) +
              kf->H[1][1] * (kf->H[0][0] * kf->P[0][1] + kf->H[0][1] * kf->P[1][1]);
    S[1][1] = kf->H[1][0] * (kf->H[1][0] * kf->P[0][0] + kf->H[1][1] * kf->P[1][0]) +
              kf->H[1][1] * (kf->H[1][0] * kf->P[0][1] + kf->H[1][1] * kf->P[1][1]) + kf->R[1][1];
    double det = S[0][0] * S[1][1] - S[0][1] * S[1][0];
    if (fabs(det) < 1e-10) return;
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
    kf->x[0] += K[0][0] * y[0] + K[0][1] * y[1];
    kf->x[1] += K[1][0] * y[0] + K[1][1] * y[1];
    kf->x[0] = wrap_angle(kf->x[0]);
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
    
    // ESP-NOW data offset: radiotap + 802.11 MAC header + ESP-NOW vendor specific header
    // radiotap_len + 24 (MAC header) + 4 (category/OUI) + 1 (element ID) + 1 (length) + 3 (OUI) + 1 (type) + 4 (version/random)
    int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;
    
    // ESP-NOW adds 1-byte header (0x01) before our data - skip it!
    data_offset += 1;
    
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
    printf("â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•\n");
    printf("PACKET #%lu DETAILS\n", pkt_num);
    printf("â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•\n");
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
    printf("â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•\n");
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

    attach_filter = setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf));
    if (attach_filter == -1) {
        perror("Failed to attach BPF filter");
        close(fd);
        return -1;
    }

    // Linux-ESPNOW Optimization 1: Set socket priority to 7 (highest for network traffic)
    int priority = 7;
    if (setsockopt(fd, SOL_SOCKET, SO_PRIORITY, &priority, sizeof(priority)) < 0) {
        perror("Warning: Failed to set socket priority");
        // Non-fatal, continue
    }

    // Linux-ESPNOW Optimization 2: Increase socket receive buffer to 1MB
    int bufsize = 1024 * 1024;  // 1 MB
    if (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize)) < 0) {
        perror("Warning: Failed to set socket buffer size");
        // Non-fatal, continue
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
    
    // Use cached source MAC address (no ioctl needed - huge performance gain!)
    uint8_t *src_mac = cached_src_mac;
    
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
    kalman_init(&md->kf);  // Legacy compatibility (unused)
    
    // Initialize EKF with 2-DOF arm parameters
    // L1 = L2 = 0.3m (30cm links), typical for small planar manipulator
    ekf_init(&md->ekf, 0.3, 0.3, PROCESS_NOISE, MEASUREMENT_NOISE);
    
    dobs_init(&md->dobs);
}

void process_motor_packet(MotorData *md, MotorState *state, uint8_t *src_mac, double current_time) {
    pthread_mutex_t *mutex = (state->motor_id == MOTOR_ID_1) ? &motor1_mutex : &motor2_mutex;
    
    pthread_mutex_lock(mutex);
    
    // Calculate RTT (Round-Trip Time) and bilateral delay
    pthread_mutex_lock(&stats_mutex);
    
    // Per-motor RTT: command sent to this motor â†’ state received from this motor
    double last_cmd_time = (state->motor_id == MOTOR_ID_1) ? stats.last_command_time_m1 : stats.last_command_time_m2;
    
    // Bilateral delay: state from OTHER motor â†’ command to THIS motor
    // This measures the force reflection delay: Motor1 moves â†’ Motor2 feels force
    double other_state_time = (state->motor_id == MOTOR_ID_1) ? stats.last_state_time_m2 : stats.last_state_time_m1;
    double this_cmd_time = (state->motor_id == MOTOR_ID_1) ? stats.last_command_time_m1 : stats.last_command_time_m2;
    
    // Update state receive time for this motor
    if (state->motor_id == MOTOR_ID_1) {
        stats.last_state_time_m1 = current_time;
    } else {
        stats.last_state_time_m2 = current_time;
    }
    
    pthread_mutex_unlock(&stats_mutex);
    
    // Compute RTT for this motor (commandâ†’response)
    double rtt_ms = 0;
    int have_rtt = 0;
    if (last_cmd_time > 0) {
        rtt_ms = (current_time - last_cmd_time) * 1000.0;  // Convert to ms
        if (rtt_ms > 0 && rtt_ms < 100.0) {  // Sanity check (0-100ms)
            have_rtt = 1;
        }
    }
    
    // Compute bilateral delay (other motor state â†’ this motor command â†’ this motor state)
    double bilateral_delay_ms = 0;
    int have_bilateral = 0;
    if (this_cmd_time > 0 && other_state_time > 0 && this_cmd_time > other_state_time) {
        bilateral_delay_ms = (current_time - other_state_time) * 1000.0;
        if (bilateral_delay_ms > 0 && bilateral_delay_ms < 200.0) {  // Sanity check
            have_bilateral = 1;
        }
    }
    
    // Update raw state
    memcpy(&md->raw_state, state, sizeof(MotorState));
    memcpy(md->src_mac, src_mac, 6);
    md->last_update_time = current_time;
    md->packet_count++;
    md->fresh = 1;
    
    // Check for packet loss
    // CRITICAL FIX: ESP32 increments the HIGH BYTE (byte 3), NOT the low byte!
    // When read as little-endian uint16_t:
    //   seq_num = 0x9900 means byte[2]=0x00, byte[3]=0x99
    //   seq_num = 0x9A00 means byte[2]=0x00, byte[3]=0x9A
    // So we need to extract the HIGH byte (>> 8) for sequence tracking!
    if (md->seq_initialized) {
        uint8_t current_seq_high = (state->seq_num >> 8) & 0xFF;  // Extract HIGH byte (byte 3)
        uint8_t last_seq_high = (md->last_seq_num >> 8) & 0xFF;   // Extract HIGH byte from last
        uint8_t expected_seq_high = (last_seq_high + 1) & 0xFF;   // Expected (wraps at 256)
        
        if (current_seq_high != expected_seq_high) {
            // Calculate packets lost (handle 8-bit wraparound)
            // Use modular arithmetic to handle both normal and wraparound cases correctly
            uint32_t diff = (current_seq_high + 256 - expected_seq_high) % 256;
            
            // Sanity check: if diff is huge (>200), probably ESP32 restarted
            if (diff > 0 && diff < 200) {
                md->packets_lost += diff;
                // Packet loss tracked silently for performance
            } else if (diff >= 200) {
                // Huge diff - probably ESP32 restarted (ignored silently)
            }
        }
    } else {
        // First packet - just initialize
        md->seq_initialized = 1;
    }
    md->last_seq_num = state->seq_num;
    
    // Update sequence number for packet loss tracking
    md->last_seq_num = state->seq_num;
    
    // ========================================================================
    // EXTENDED KALMAN FILTER UPDATE (2-DOF ARM MODEL)
    // ========================================================================
    // Computational cost: ~3-5ms due to trigonometric Jacobian computation
    // This justifies centralized architecture: PC can handle this, ESP32 cannot!
    // ========================================================================
    
    double dt = (md->packet_count > 1) ? 0.002 : 0.001;  // 500Hz RX rate (2ms between packets)
    
    // Store predicted position before update (for innovation tracking)
    double predicted_position = md->ekf.x[0];  // θ1 prediction
    
    // EKF Prediction: Propagate state using nonlinear dynamics
    ekf_predict(&md->ekf, dt);
    
    // EKF Update: Correct using encoder measurements
    // We measure joint angles only (θ1, θ2); end-effector position is inferred
    double theta1_meas = state->position;
    double theta2_meas = (md == &motor2_data) ? 0.0 : state->position;  // Simplification: motor ID mapping
    ekf_update(&md->ekf, theta1_meas, theta2_meas);
    
    // Extract filtered state for control
    md->filtered_position = md->ekf.x[0];  // θ1
    md->filtered_velocity = md->ekf.x[1];  // ω1
    
    // Track EKF innovation (difference between measurement and prediction)
    double innovation = 0;
    int have_innovation = 0;
    if (md->ekf.initialized) {
        innovation = fabs(angle_diff(state->position, predicted_position));
        have_innovation = 1;
    }
    
    // Disturbance observer update
    dobs_estimate(&md->dobs, md->filtered_velocity, md->last_commanded_torque, state->timestamp_us);
    
    // Contact detection
    // (Will be used in control loop)
    
    // CRITICAL: Release motor mutex BEFORE locking stats mutex to avoid deadlock!
    pthread_mutex_unlock(mutex);
    
    // Update RTT statistics (AFTER releasing motor mutex)
    if (have_rtt) {
        pthread_mutex_lock(&stats_mutex);
        if (state->motor_id == MOTOR_ID_1) {
            stats.rtt_sum_ms_m1 += rtt_ms;
            stats.rtt_count_m1++;
        } else {
            stats.rtt_sum_ms_m2 += rtt_ms;
            stats.rtt_count_m2++;
        }
        if (stats.rtt_count_m1 + stats.rtt_count_m2 == 1 || rtt_ms < stats.rtt_min_ms) stats.rtt_min_ms = rtt_ms;
        if (stats.rtt_count_m1 + stats.rtt_count_m2 == 1 || rtt_ms > stats.rtt_max_ms) stats.rtt_max_ms = rtt_ms;
        pthread_mutex_unlock(&stats_mutex);
    }
    
    // Update bilateral delay statistics
    if (have_bilateral) {
        pthread_mutex_lock(&stats_mutex);
        stats.bilateral_delay_sum_ms += bilateral_delay_ms;
        stats.bilateral_delay_count++;
        pthread_mutex_unlock(&stats_mutex);
    }
    
    // Update Kalman innovation statistics (AFTER releasing motor mutex)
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
    
    int packet_count = 0;
    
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
        
        packet_count++;
        if (packet_count <= 20 || packet_count % 100 == 0) {
            printf("[RX] Raw packet #%d, len=%ld\n", packet_count, (long)len);
        }

        // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
        // STAGE 1: Raw packet received from recvfrom()
        // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
        pthread_mutex_lock(&stats_mutex);
        stats.stage1_raw_packets++;
        pthread_mutex_unlock(&stats_mutex);
        
        // Ignore packets that are too small
        if (len < 50) {
            pthread_mutex_lock(&stats_mutex);
            stats.stage_too_small++;
            pthread_mutex_unlock(&stats_mutex);
            continue;
        }
        
        // EARLY MAC FILTERING: Extract source MAC and check if it's from our WiFi dongle
        // This saves CPU by not parsing our own transmitted packets at all
        int radiotap_len = buffer[2] | (buffer[3] << 8);
        if (radiotap_len > 0 && radiotap_len < len - 50) {
            uint8_t quick_src_mac[6];
            extract_mac(buffer, radiotap_len, quick_src_mac);
            
            // Ignore packets from our own WiFi dongle (we sent these)
            if (mac_equals(quick_src_mac, PC_WIFI_MAC)) {
                pthread_mutex_lock(&stats_mutex);
                stats.stage_own_packet++;
                pthread_mutex_unlock(&stats_mutex);
                continue;  // Skip parsing entirely - this is our own packet
            }
        }
        
        // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
        // STAGE 2: Parse ESP-NOW packet structure
        // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
        int result = parse_espnow_data(buffer, len, &state, src_mac);
        
        if (result == 0) {
            // Successfully parsed
            pthread_mutex_lock(&stats_mutex);
            uint64_t pkt_num = ++stats.total_packets_rx;
            stats.stage2_parsed_ok++;  // STAGE 2 SUCCESS (fixed missing ++)
            pthread_mutex_unlock(&stats_mutex);
            
            double current_time = get_time_seconds();
            
            // Debug: Print detailed packet info every N packets
#if DEBUG_PACKET_DETAIL
            if (pkt_num % DEBUG_PACKET_INTERVAL == 0) {
                // Determine routing based on MAC address
                char routing_info[128] = "Unknown";
                
                if (mac_equals(src_mac, MOTOR1_MAC)) {
                    snprintf(routing_info, sizeof(routing_info), "Motor 1 (MAC match A8:42:...)");
                } else if (mac_equals(src_mac, MOTOR2_MAC)) {
                    snprintf(routing_info, sizeof(routing_info), "Motor 2 (MAC match AC:67:...)");
                } else {
                    snprintf(routing_info, sizeof(routing_info), "âš ï¸  DROPPED (MAC not whitelisted)");
                }
                
                debug_print_packet(pkt_num, &state, src_mac, routing_info);
            }
#endif
            
            // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
            // STAGE 3: Route packet to Motor 1 or Motor 2 based on MAC address
            // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
            // STRICT MAC WHITELIST:
            // Motor 1 = A8:42:E3:CA:2D:E4
            // Motor 2 = AC:67:B2:2A:7A:40
            // This ensures each physical ESP32 is always routed to the correct motor structure
            int routed = 0;
            
            // Check if MAC matches Motor 1 (A8:42:...)
            if (mac_equals(src_mac, MOTOR1_MAC)) {
                process_motor_packet(&motor1_data, &state, src_mac, current_time);
                routed = 1;
                pthread_mutex_lock(&stats_mutex);
                stats.packets_routed_m1++;
                stats.stage3_routed_ok++;  // STAGE 3 SUCCESS
                pthread_mutex_unlock(&stats_mutex);
            }
            // Check if MAC matches Motor 2 (AC:67:...)
            else if (mac_equals(src_mac, MOTOR2_MAC)) {
                process_motor_packet(&motor2_data, &state, src_mac, current_time);
                routed = 1;
                pthread_mutex_lock(&stats_mutex);
                stats.packets_routed_m2++;
                stats.stage3_routed_ok++;  // STAGE 3 SUCCESS
                pthread_mutex_unlock(&stats_mutex);
            }
            
            // Drop packets from unknown MAC addresses
            if (!routed) {
                pthread_mutex_lock(&stats_mutex);
                uint64_t unknown_count = ++stats.packets_unknown_motor;
                stats.stage_route_fail++;  // STAGE 3 FAILURE
                pthread_mutex_unlock(&stats_mutex);
                
                // Print warning for first 20 unknown MACs (to help debug MAC address issues)
                if (unknown_count <= 20) {
                    printf("[RX] âš ï¸  Packet from UNKNOWN MAC (dropped at routing): ");
                    print_mac(src_mac);
                    printf(" (motor_id=%d, seq=%u, pos=%.3f)\n", 
                           state.motor_id, state.seq_num, state.position);
                    
                    // Show expected MACs for comparison
                    if (unknown_count == 1) {
                        printf("     Expected Motor 1 MAC: ");
                        print_mac(MOTOR1_MAC);
                        printf("\n");
                        printf("     Expected Motor 2 MAC: ");
                        print_mac(MOTOR2_MAC);
                        printf("\n");
                    }
                }
            }
        } else {
            // Parse failed
            pthread_mutex_lock(&stats_mutex);
            stats.parse_errors++;
            stats.stage_parse_fail++;  // STAGE 2 FAILURE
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
    
    // Control thread started (silent for performance)
    
    int consecutive_errors = 0;  // Track consecutive send failures
    
    // Cached motor state (persists across iterations for when mutex is busy)
    double m1_pos = 0.0, m1_vel = 0.0, m1_dist = 0.0;
    
    while (running) {
        iteration_count++;
        double current_time = get_time_seconds();
        
        // ============================================================
        // DEADLINE-BASED KALMAN FILTERING (500 Hz)
        // ============================================================
        // UNIQUE FEATURE: Kalman predict runs EVERY control cycle (500 Hz)
        // regardless of packet arrival. This maintains smooth state estimates
        // even during packet loss - critical for stable bilateral control
        // over unreliable wireless ESP-NOW link.
        //
        // When packet arrives: UPDATE step (measurement correction)
        // When no packet:      PREDICT only (propagate state forward)
        // ============================================================
        
        const double dt = 0.004;  // 250 Hz control deadline (4 ms)
        
        int motor1_fresh;
        
        // MOTOR 1: Try to get fresh data (non-blocking)
        // If mutex is busy (RX thread processing), use cached values from last cycle
        if (pthread_mutex_trylock(&motor1_mutex) == 0) {
            // Got the lock quickly - read fresh data
            motor1_fresh = motor1_data.fresh;
            
            if (!motor1_fresh) {
                // NO NEW PACKET: Run prediction only (propagate state forward using EKF)
                ekf_predict(&motor1_data.ekf, dt);
                motor1_data.filtered_position = motor1_data.ekf.x[0];  // θ1
                motor1_data.filtered_velocity = motor1_data.ekf.x[1];  // ω1
                motor1_data.packets_stale++;  // Track how many cycles we're predicting
            }
            // else: Fresh packet means RX thread already ran predict+update
            
            // Update cached values
            m1_pos = motor1_data.filtered_position;
            m1_vel = motor1_data.filtered_velocity;
            m1_dist = motor1_data.dobs.disturbance;
            motor1_data.fresh = 0;  // Mark as used
            pthread_mutex_unlock(&motor1_mutex);
        }
        // else: Mutex busy - use cached values from previous iteration
        
        // UNILATERAL: Virtual master at origin
        double m2_pos = 0.0;
        double m2_vel = 0.0;
        
        // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
        // STAGE 4: Control algorithm processing (UNILATERAL impedance control)
        // â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•â•
        // UNILATERAL MODE: Always run at CONTROL_LOOP_HZ (send commands every cycle)
        // Motor 1 tracks virtual master at (0,0) regardless of packet arrival
        
        pthread_mutex_lock(&stats_mutex);
        stats.stage4_control_processed++;
        stats.control_async++;  // Always async in unilateral mode
        pthread_mutex_unlock(&stats_mutex);
        
        // Calculate errors for statistics and logging
        double pos_error_1to2 = angle_diff(m1_pos, m2_pos);  // Error from virtual master (0,0)
        double vel_error_1to2 = m1_vel - m2_vel;
        
        // UNILATERAL: Compute control for Motor 1 tracking virtual master at (0,0)
        double torque1 = linear_impedance_control(
            m2_pos, m2_vel,  // Virtual master (0, 0)
            m1_pos, m1_vel,  // Follower (motor 1)
            m1_dist
        );
        
        // Store commanded torque
        pthread_mutex_lock(&motor1_mutex);
        motor1_data.last_commanded_torque = torque1;
        pthread_mutex_unlock(&motor1_mutex);
        
        // Record command send time for RTT calculation (do this AFTER control, before send)
        double cmd_send_time = current_time;  // Use already-captured time
        
        // Send command to Motor 1
        MotorCommand cmd1 = {
            .motor_id = MOTOR_ID_1,
            .padding1 = 0,
            .padding2 = 0,
            .padding3 = 0,
            .position = (float)m1_pos,
            .velocity = (float)m1_vel,
            .torque = (float)torque1,
            .timestamp = (float)get_time_us(),
            .reserved = 0.0f
        };
        
        int result1 = send_motor_command(tx_sockfd, dev, MOTOR1_MAC, &cmd1);
        
        // Track consecutive errors
        if (result1 != 0) {
            consecutive_errors++;
            if (consecutive_errors > 100) {
                consecutive_errors = 0;
            }
        } else {
            consecutive_errors = 0;
        }
        
        // Batch statistics update (single lock)
        pthread_mutex_lock(&stats_mutex);
        stats.commands_sent += 1;
        if (result1 == 0) stats.stage5_commands_sent++;
        if (result1 != 0) stats.commands_failed++;
        stats.position_error_sum += fabs(pos_error_1to2);
        stats.position_error_count++;
        stats.velocity_error_sum += fabs(vel_error_1to2);
        stats.velocity_error_count++;
        stats.last_command_time_m1 = cmd_send_time;  // Update here to batch with other stats
        pthread_mutex_unlock(&stats_mutex);
        
        // Sleep until next iteration (absolute timing for precise 250 Hz)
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
        
        // Simple status: RX, TX, and packet loss only
        printf("[%.0f] RX: %lu (M1:%lu M2:%lu) TX: %lu Lost: M1=%lu M2=%lu\n",
            elapsed,
            stats.total_packets_rx,
            motor1_data.packet_count,
            motor2_data.packet_count,
            stats.commands_sent,
            motor1_data.packets_lost,
            motor2_data.packets_lost
        );
        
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
    
    // Create sockets: RX with BPF filter, TX without filter
    struct sock_fprog bpf = {
        .len = FILTER_LENGTH,
        .filter = bpfcode,
    };
    
    sockfd = create_raw_socket(interface, &bpf);
    if (sockfd < 0) {
        fprintf(stderr, "âŒ Failed to create RX socket\n");
        return 1;
    }
    printf("âœ… RX socket created with BPF filter\n");
    
    tx_sockfd = create_tx_socket(interface);
    if (tx_sockfd < 0) {
        fprintf(stderr, "âŒ Failed to create TX socket\n");
        close(sockfd);
        return 1;
    }
    printf("âœ… TX socket created (no filter)\n\n");

    // Cache interface MAC address once (avoid expensive ioctl on every send!)
    struct ifreq ifr_mac;
    memset(&ifr_mac, 0, sizeof(ifr_mac));
    strncpy(ifr_mac.ifr_name, interface, IFNAMSIZ - 1);
    if (ioctl(tx_sockfd, SIOCGIFHWADDR, &ifr_mac) == -1) {
        fprintf(stderr, "Failed to get interface MAC\n");
        close(sockfd); close(tx_sockfd);
        return 1;
    }
    memcpy(cached_src_mac, ifr_mac.ifr_hwaddr.sa_data, 6);
    printf("Cached MAC: %02X:%02X:%02X:%02X:%02X:%02X\n\n", cached_src_mac[0], cached_src_mac[1], cached_src_mac[2], cached_src_mac[3], cached_src_mac[4], cached_src_mac[5]);
    
    // Cache interface MAC address once (avoid expensive ioctl on every send!)
    struct ifreq ifr_mac;
    memset(&ifr_mac, 0, sizeof(ifr_mac));
    strncpy(ifr_mac.ifr_name, interface, IFNAMSIZ - 1);
    if (ioctl(tx_sockfd, SIOCGIFHWADDR, &ifr_mac) == -1) {
        fprintf(stderr, "Failed to get interface MAC address\n");
        close(sockfd);
        close(tx_sockfd);
        return 1;
    }
    memcpy(cached_src_mac, ifr_mac.ifr_hwaddr.sa_data, 6);
    printf("Cached MAC: %02X:%02X:%02X:%02X:%02X:%02X\n\n",
           cached_src_mac[0], cached_src_mac[1], cached_src_mac[2],
           cached_src_mac[3], cached_src_mac[4], cached_src_mac[5]);
    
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
    
    printf("âœ… All threads started\n\n");
    printf("âœ… System ready. Press Ctrl+C to stop.\n\n");
    fflush(stdout);  // Ensure output is visible
    
    // Wait for threads
    pthread_join(rx_thread, NULL);
    pthread_join(control_thread, NULL);
    pthread_join(status_thread, NULL);
    
    // Cleanup
    printf("\n[Main] Shutting down...\n");
    
    close(sockfd);
    close(tx_sockfd);
    
    return 0;
}
