/*
 * Gateway-Based Bilateral Teleoperation Control (MINIMAL BENCHMARK VERSION)
 * 
 * Stripped down to bare essentials: PD control + Kalman filtering only
 * No printing, no statistics - just fast control loop for fair comparison
 * 
 * Compile: gcc -o bilateral_teleop_gateway bilateral_teleop_gateway_minimal.c -O3 -Wall -lm -lpthread
 * Run: sudo ./bilateral_teleop_gateway /dev/ttyUSB0
 */

#define _POSIX_C_SOURCE 199309L
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <math.h>
#include <pthread.h>

//=============================================================================
// CONFIGURATION
//=============================================================================

#define SERIAL_BAUD B921600
#define MIN_CONTROL_HZ 100
#define MAX_CONTROL_HZ 1500
#define RATE_DETECTION_SAMPLES 50  // Number of packets to average for rate detection

// Motor IDs
#define MOTOR_ID_1 1
#define MOTOR_ID_2 2

// Control parameters
#define KP 8.0
#define KD 0.5
#define DAMPING 0.1
#define TORQUE_CLAMP 2.0

// Kalman filter parameters
#define PROCESS_NOISE 0.01
#define MEASUREMENT_NOISE 0.1

// Motor MACs
static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};
static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

//=============================================================================
// DATA STRUCTURES
//=============================================================================

typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    uint8_t padding;
    uint16_t seq_num;
    uint8_t padding2[4];
    uint32_t timestamp_us;
    float position;
    float velocity;
    float torque;
} MotorState;

typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    uint8_t padding1;
    uint16_t seq_num;
    float position;
    float velocity;
    float torque;
    float timestamp;
    float reserved;
} MotorCommand;

typedef struct {
    double x[2];        // [position, velocity]
    double P[2][2];     // Covariance
    int initialized;
} KalmanFilter;

typedef struct {
    MotorState raw_state;
    uint8_t src_mac[6];
    uint16_t last_seq_num;
    int seq_initialized;
    int fresh;
    KalmanFilter kf;
    
    // Dynamic rate detection
    double last_rx_time;
    double rx_interval_sum;
    int rx_interval_count;
    int detected_hz;
} MotorData;

//=============================================================================
// GLOBAL STATE
//=============================================================================

static volatile int running = 1;
static int serial_fd = -1;
static MotorData motor1_data = {0};
static MotorData motor2_data = {0};
static pthread_mutex_t motor1_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t motor2_mutex = PTHREAD_MUTEX_INITIALIZER;
static uint16_t motor1_seq = 0;
static uint16_t motor2_seq = 0;
static int current_control_hz = 500;  // Start at default, will auto-adjust

// Statistics for troubleshooting
static struct {
    uint32_t motor1_rx;
    uint32_t motor2_rx;
    uint32_t motor1_tx;
    uint32_t motor2_tx;
    uint32_t serial_errors;
    double start_time;
} stats = {0};

//=============================================================================
// HELPER FUNCTIONS
//=============================================================================

void signal_handler(int signum) {
    running = 0;
}

double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

int mac_equals(const uint8_t *mac1, const uint8_t *mac2) {
    return memcmp(mac1, mac2, 6) == 0;
}

double wrap_angle(double angle) {
    while (angle > M_PI) angle -= 2.0 * M_PI;
    while (angle < -M_PI) angle += 2.0 * M_PI;
    return angle;
}

double angle_diff(double a, double b) {
    return wrap_angle(a - b);
}

//=============================================================================
// KALMAN FILTER
//=============================================================================

void kalman_init(KalmanFilter *kf) {
    kf->x[0] = 0.0;
    kf->x[1] = 0.0;
    kf->P[0][0] = 1.0;
    kf->P[0][1] = 0.0;
    kf->P[1][0] = 0.0;
    kf->P[1][1] = 1.0;
    kf->initialized = 0;
}

void kalman_predict(KalmanFilter *kf, double dt) {
    if (!kf->initialized || dt <= 0 || dt > 0.1) return;
    
    double x_new[2];
    x_new[0] = kf->x[0] + dt * kf->x[1];
    x_new[1] = kf->x[1];
    
    kf->x[0] = wrap_angle(x_new[0]);
    kf->x[1] = x_new[1];
    
    double P00 = kf->P[0][0] + dt * (kf->P[0][1] + kf->P[1][0]) + dt*dt * kf->P[1][1] + PROCESS_NOISE;
    double P01 = kf->P[0][1] + dt * kf->P[1][1];
    double P10 = kf->P[1][0] + dt * kf->P[1][1];
    double P11 = kf->P[1][1] + PROCESS_NOISE;
    
    kf->P[0][0] = P00;
    kf->P[0][1] = P01;
    kf->P[1][0] = P10;
    kf->P[1][1] = P11;
}

void kalman_update(KalmanFilter *kf, double position, double velocity) {
    if (!kf->initialized) {
        kf->x[0] = position;
        kf->x[1] = velocity;
        kf->initialized = 1;
        return;
    }
    
    double pos_diff = angle_diff(position, kf->x[0]);
    double z[2] = {kf->x[0] + pos_diff, velocity};
    double y[2] = {z[0] - kf->x[0], z[1] - kf->x[1]};
    
    double S[2][2];
    S[0][0] = kf->P[0][0] + MEASUREMENT_NOISE;
    S[0][1] = kf->P[0][1];
    S[1][0] = kf->P[1][0];
    S[1][1] = kf->P[1][1] + MEASUREMENT_NOISE;
    
    double det = S[0][0] * S[1][1] - S[0][1] * S[1][0];
    if (fabs(det) < 1e-10) return;
    
    double S_inv[2][2];
    S_inv[0][0] = S[1][1] / det;
    S_inv[0][1] = -S[0][1] / det;
    S_inv[1][0] = -S[1][0] / det;
    S_inv[1][1] = S[0][0] / det;
    
    double K[2][2];
    K[0][0] = kf->P[0][0]*S_inv[0][0] + kf->P[0][1]*S_inv[1][0];
    K[0][1] = kf->P[0][0]*S_inv[0][1] + kf->P[0][1]*S_inv[1][1];
    K[1][0] = kf->P[1][0]*S_inv[0][0] + kf->P[1][1]*S_inv[1][0];
    K[1][1] = kf->P[1][0]*S_inv[0][1] + kf->P[1][1]*S_inv[1][1];
    
    kf->x[0] += K[0][0] * y[0] + K[0][1] * y[1];
    kf->x[1] += K[1][0] * y[0] + K[1][1] * y[1];
    kf->x[0] = wrap_angle(kf->x[0]);
    
    double IK[2][2];
    IK[0][0] = 1.0 - K[0][0];
    IK[0][1] = -K[0][1];
    IK[1][0] = -K[1][0];
    IK[1][1] = 1.0 - K[1][1];
    
    double P_new[2][2];
    P_new[0][0] = IK[0][0]*kf->P[0][0] + IK[0][1]*kf->P[1][0];
    P_new[0][1] = IK[0][0]*kf->P[0][1] + IK[0][1]*kf->P[1][1];
    P_new[1][0] = IK[1][0]*kf->P[0][0] + IK[1][1]*kf->P[1][0];
    P_new[1][1] = IK[1][0]*kf->P[0][1] + IK[1][1]*kf->P[1][1];
    
    kf->P[0][0] = P_new[0][0];
    kf->P[0][1] = P_new[0][1];
    kf->P[1][0] = P_new[1][0];
    kf->P[1][1] = P_new[1][1];
}

//=============================================================================
// SERIAL PORT
//=============================================================================

int open_serial_port(const char *device) {
    int fd = open(device, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) return -1;
    
    struct termios tty;
    if (tcgetattr(fd, &tty) < 0) {
        close(fd);
        return -1;
    }
    
    cfsetospeed(&tty, SERIAL_BAUD);
    cfsetispeed(&tty, SERIAL_BAUD);
    
    tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;
    tty.c_cflag &= ~(PARENB | PARODD);
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CRTSCTS;
    tty.c_lflag = 0;
    tty.c_oflag = 0;
    tty.c_cc[VMIN] = 1;
    tty.c_cc[VTIME] = 1;
    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
    
    if (tcsetattr(fd, TCSANOW, &tty) < 0) {
        close(fd);
        return -1;
    }
    
    return fd;
}

int send_command(uint8_t *target_mac, MotorCommand *cmd) {
    if (serial_fd < 0) return -1;
    
    uint8_t packet[31];
    memcpy(packet, target_mac, 6);
    memcpy(packet + 6, cmd, 24);
    packet[30] = '\n';
    
    ssize_t written = write(serial_fd, packet, 31);
    return (written == 31) ? 0 : -1;
}

//=============================================================================
// MOTOR DATA PROCESSING
//=============================================================================

void process_motor_packet(MotorData *motor, MotorState *state, uint8_t *src_mac, double current_time) {
    pthread_mutex_t *mutex = (motor == &motor1_data) ? &motor1_mutex : &motor2_mutex;
    
    pthread_mutex_lock(mutex);
    
    memcpy(&motor->raw_state, state, sizeof(MotorState));
    memcpy(motor->src_mac, src_mac, 6);
    motor->fresh = 1;
    
    // Track RX stats
    if (motor == &motor1_data) {
        stats.motor1_rx++;
    } else {
        stats.motor2_rx++;
    }
    
    // Detect incoming packet rate
    if (motor->last_rx_time > 0) {
        double interval = current_time - motor->last_rx_time;
        motor->rx_interval_sum += interval;
        motor->rx_interval_count++;
        
        // Update detected frequency after collecting enough samples
        if (motor->rx_interval_count >= RATE_DETECTION_SAMPLES) {
            double avg_interval = motor->rx_interval_sum / motor->rx_interval_count;
            int new_hz = (int)(1.0 / avg_interval);
            
            // Clamp to reasonable range
            if (new_hz < MIN_CONTROL_HZ) new_hz = MIN_CONTROL_HZ;
            if (new_hz > MAX_CONTROL_HZ) new_hz = MAX_CONTROL_HZ;
            
            motor->detected_hz = new_hz;
            
            // Reset for next measurement window
            motor->rx_interval_sum = 0;
            motor->rx_interval_count = 0;
            
            // Update global control rate (use motor1 as reference)
            if (motor == &motor1_data) {
                current_control_hz = new_hz;
            }
        }
    }
    motor->last_rx_time = current_time;
    
    if (motor->seq_initialized) {
        uint16_t expected = (motor->last_seq_num + 1) & 0xFFFF;
        if (state->seq_num != expected) {
            // Packet loss detected (but we don't log it)
        }
    } else {
        motor->seq_initialized = 1;
    }
    motor->last_seq_num = state->seq_num;
    
    kalman_update(&motor->kf, state->position, state->velocity);
    
    pthread_mutex_unlock(mutex);
}

//=============================================================================
// RX THREAD
//=============================================================================

void *rx_thread_func(void *arg) {
    uint8_t buffer[256];
    int buffer_pos = 0;
    
    while (running) {
        uint8_t byte;
        ssize_t n = read(serial_fd, &byte, 1);
        
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            break;
        }
        
        if (n == 0) continue;
        
        if (byte == '\n') {
            if (buffer_pos == 30) {
                uint8_t src_mac[6];
                MotorState state;
                
                memcpy(src_mac, buffer, 6);
                memcpy(&state, buffer + 6, 24);
                
                double current_time = get_time_seconds();
                
                if (mac_equals(src_mac, MOTOR1_MAC)) {
                    process_motor_packet(&motor1_data, &state, src_mac, current_time);
                } else if (mac_equals(src_mac, MOTOR2_MAC)) {
                    process_motor_packet(&motor2_data, &state, src_mac, current_time);
                }
            }
            buffer_pos = 0;
        } else {
            if (buffer_pos < sizeof(buffer)) {
                buffer[buffer_pos++] = byte;
            } else {
                buffer_pos = 0;
            }
        }
    }
    
    return NULL;
}

//=============================================================================
// CONTROL THREAD
//=============================================================================

void *control_thread_func(void *arg) {
    struct timespec next_wakeup;
    clock_gettime(CLOCK_MONOTONIC, &next_wakeup);
    
    int last_control_hz = current_control_hz;
    double last_stats_time = get_time_seconds();  // Initialize here
    
    while (running) {
        // Recalculate timing if frequency changed
        if (current_control_hz != last_control_hz) {
            last_control_hz = current_control_hz;
        }
        
        double dt = 1.0 / current_control_hz;
        struct timespec loop_interval;
        loop_interval.tv_sec = 0;
        loop_interval.tv_nsec = (1000000000LL / current_control_hz);
        
        double current_time = get_time_seconds();
        
        pthread_mutex_lock(&motor1_mutex);
        pthread_mutex_lock(&motor2_mutex);
        
        // ALWAYS predict at fixed rate (1500 Hz)
        kalman_predict(&motor1_data.kf, dt);
        kalman_predict(&motor2_data.kf, dt);
        
        // Use Kalman filtered states (predicted if no fresh data, updated if fresh data arrived)
        double pos1 = motor1_data.kf.x[0];
        double vel1 = motor1_data.kf.x[1];
        double pos2 = motor2_data.kf.x[0];
        double vel2 = motor2_data.kf.x[1];
        
        // Clear fresh flags
        motor1_data.fresh = 0;
        motor2_data.fresh = 0;
        
        pthread_mutex_unlock(&motor2_mutex);
        pthread_mutex_unlock(&motor1_mutex);
        
        // ALWAYS compute control and send commands at fixed rate
        // For single-motor testing: motor2 stays at (0,0) if not connected
        double error1 = angle_diff(pos2, pos1);
        double error2 = angle_diff(pos1, pos2);
        
        double torque1 = KP * error1 + KD * (vel2 - vel1) - DAMPING * vel1;
        double torque2 = KP * error2 + KD * (vel1 - vel2) - DAMPING * vel2;
        
        // Clamp torques
        if (torque1 > TORQUE_CLAMP) torque1 = TORQUE_CLAMP;
        if (torque1 < -TORQUE_CLAMP) torque1 = -TORQUE_CLAMP;
        if (torque2 > TORQUE_CLAMP) torque2 = TORQUE_CLAMP;
        if (torque2 < -TORQUE_CLAMP) torque2 = -TORQUE_CLAMP;
        
        MotorCommand cmd1 = {
            .motor_id = MOTOR_ID_1,
            .padding1 = 0,
            .seq_num = motor1_seq++,
            .position = pos2,
            .velocity = vel2,
            .torque = torque1,
            .timestamp = current_time * 1e6,
            .reserved = 0.0f
        };
        
        MotorCommand cmd2 = {
            .motor_id = MOTOR_ID_2,
            .padding1 = 0,
            .seq_num = motor2_seq++,
            .position = pos1,
            .velocity = vel1,
            .torque = torque2,
            .timestamp = current_time * 1e6,
            .reserved = 0.0f
        };
        
        // Send commands (serial writes are fast, no separate thread needed)
        if (send_command(MOTOR1_MAC, &cmd1) == 0) {
            stats.motor1_tx++;
        }
        if (send_command(MOTOR2_MAC, &cmd2) == 0) {
            stats.motor2_tx++;
        }
        
        // Print stats every 2 seconds
        if (current_time - last_stats_time >= 2.0) {
            double elapsed = current_time - stats.start_time;
            printf("\r[%.1fs] M1: RX=%u TX=%u | M2: RX=%u TX=%u | Rate=%dHz",
                   elapsed, stats.motor1_rx, stats.motor1_tx, 
                   stats.motor2_rx, stats.motor2_tx,
                   current_control_hz);
            fflush(stdout);
            last_stats_time = current_time;
        }
        
        // Sleep until next iteration (fixed rate timing)
        next_wakeup.tv_nsec += loop_interval.tv_nsec;
        if (next_wakeup.tv_nsec >= 1000000000LL) {
            next_wakeup.tv_nsec -= 1000000000LL;
            next_wakeup.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, NULL);
    }
    
    return NULL;
}

//=============================================================================
// MAIN
//=============================================================================

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <serial_device>\n", argv[0]);
        return 1;
    }
    
    serial_fd = open_serial_port(argv[1]);
    if (serial_fd < 0) return 1;
    
    kalman_init(&motor1_data.kf);
    kalman_init(&motor2_data.kf);
    stats.start_time = get_time_seconds();
    
    printf("==============================================================\n");
    printf("Gateway Bilateral Teleop - Minimal Version\n");
    printf("==============================================================\n");
    printf("Serial: %s @ 921600 baud\n", argv[1]);
    printf("Control: PD + Kalman filtering\n");
    printf("Waiting for motor data...\n");
    printf("==============================================================\n");
    fflush(stdout);
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    pthread_t rx_thread, control_thread;
    pthread_create(&rx_thread, NULL, rx_thread_func, NULL);
    pthread_create(&control_thread, NULL, control_thread_func, NULL);
    
    pthread_join(rx_thread, NULL);
    pthread_join(control_thread, NULL);
    
    close(serial_fd);
    return 0;
}
