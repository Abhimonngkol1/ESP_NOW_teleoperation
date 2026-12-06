/*
 * Gateway-Based Bilateral Teleoperation Control
 * 
 * Receives motor data via USB serial from ESP32 gateway (not raw sockets!)
 * Runs same control algorithms as bilateral_teleop_full_c.c
 * 
 * Architecture:
 *   Motor ESP32s → ESP-NOW → Gateway ESP32 → USB Serial → This Program
 * 
 * Benefits over raw sockets:
 * - No monitor mode required
 * - Works on Windows/Mac/Linux
 * - No packet collision (gateway handles it)
 * - Simpler code (no BPF filters, radiotap parsing)
 * - Lower latency (USB: 1ms, ESP-NOW: 2ms = 3ms total)
 * 
 * Compile: gcc -o bilateral_teleop_gateway bilateral_teleop_gateway.c -O3 -Wall -lm -lpthread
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

#define CONTROL_LOOP_HZ 1500
#define SERIAL_BAUD B921600  // Must match gateway firmware

// Motor IDs
#define MOTOR_ID_1 1
#define MOTOR_ID_2 2

// Control parameters (same as bilateral_teleop_full_c.c)
#define KP 8.0
#define KD 0.5
#define DAMPING 0.1
#define TORQUE_CLAMP 2.0

// Motor MACs (must match gateway firmware)
static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};
static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};

// Math constants
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

//=============================================================================
// DATA STRUCTURES
//=============================================================================

// Motor state (24 bytes - same as bilateral_teleop_full_c.c)
typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    uint8_t padding1;
    uint16_t seq_num;
    uint8_t padding2[4];
    uint32_t timestamp_us;
    float position;
    float velocity;
    float torque;
} MotorState;

// Motor command (24 bytes - same as bilateral_teleop_full_c.c)
typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    uint8_t padding1;
    uint8_t padding2;
    uint8_t padding3;
    float position;
    float velocity;
    float torque;
    float timestamp;
    float reserved;
} MotorCommand;

// Motor data
typedef struct {
    MotorState raw_state;
    uint8_t src_mac[6];
    double last_update_time;
    uint64_t packet_count;
    uint16_t last_seq_num;
    int seq_initialized;
    uint64_t packets_lost;
    int fresh;
    double filtered_position;
    double filtered_velocity;
} MotorData;

// Global state
static volatile int running = 1;
static int serial_fd = -1;
static MotorData motor1_data = {0};
static MotorData motor2_data = {0};
static pthread_mutex_t motor1_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t motor2_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;

// Statistics (matching bilateral_teleop_full_c.c for fair comparison)
static struct {
    uint64_t total_packets_rx;
    uint64_t packets_routed_m1;
    uint64_t packets_routed_m2;
    uint64_t packets_unknown_motor;
    uint64_t parse_errors;
    uint64_t commands_sent_m1;
    uint64_t commands_sent_m2;
    uint64_t commands_failed;
    double start_time;
    
    // Position/velocity error tracking (for control quality)
    double position_error_sum;
    uint64_t position_error_count;
    double velocity_error_sum;
    uint64_t velocity_error_count;
    
    // RTT (Round-Trip Time) tracking
    double rtt_sum_ms;
    uint64_t rtt_count;
    double rtt_min_ms;
    double rtt_max_ms;
    double last_command_time_m1;
    double last_command_time_m2;
    
    // Jitter tracking
    double last_rx_time_m1;
    double last_rx_time_m2;
    double jitter_sum_m1;
    double jitter_sum_m2;
    uint64_t jitter_count_m1;
    uint64_t jitter_count_m2;
    
    // Throughput tracking
    uint64_t bytes_rx;
    uint64_t bytes_tx;
} stats = {0};

//=============================================================================
// HELPER FUNCTIONS
//=============================================================================

void signal_handler(int signum) {
    printf("\nReceived signal %d, stopping...\n", signum);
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

void print_mac(const uint8_t *mac) {
    printf("%02X:%02X:%02X:%02X:%02X:%02X", 
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

//=============================================================================
// SERIAL PORT FUNCTIONS
//=============================================================================

int open_serial_port(const char *device) {
    int fd = open(device, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) {
        perror("Failed to open serial port");
        return -1;
    }
    
    // Configure serial port
    struct termios tty;
    if (tcgetattr(fd, &tty) < 0) {
        perror("tcgetattr failed");
        close(fd);
        return -1;
    }
    
    // Set baud rate
    cfsetospeed(&tty, SERIAL_BAUD);
    cfsetispeed(&tty, SERIAL_BAUD);
    
    // 8N1 mode
    tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;
    tty.c_cflag &= ~(PARENB | PARODD);
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CRTSCTS;
    
    // Raw mode
    tty.c_lflag = 0;
    tty.c_oflag = 0;
    tty.c_cc[VMIN] = 1;
    tty.c_cc[VTIME] = 1;
    
    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
    
    if (tcsetattr(fd, TCSANOW, &tty) < 0) {
        perror("tcsetattr failed");
        close(fd);
        return -1;
    }
    
    return fd;
}

// Send command to motor via gateway
int send_command(uint8_t *target_mac, MotorCommand *cmd) {
    if (serial_fd < 0) return -1;
    
    // Format: [6-byte MAC][24-byte command][newline]
    uint8_t packet[31];
    memcpy(packet, target_mac, 6);
    memcpy(packet + 6, cmd, 24);
    packet[30] = '\n';
    
    ssize_t written = write(serial_fd, packet, 31);
    if (written != 31) {
        return -1;
    }
    
    return 0;
}

//=============================================================================
// MOTOR DATA PROCESSING
//=============================================================================

void process_motor_packet(MotorData *motor, MotorState *state, uint8_t *src_mac, double current_time) {
    pthread_mutex_t *mutex = (motor == &motor1_data) ? &motor1_mutex : &motor2_mutex;
    int is_motor1 = (motor == &motor1_data);
    
    pthread_mutex_lock(mutex);
    
    // Copy state
    memcpy(&motor->raw_state, state, sizeof(MotorState));
    memcpy(motor->src_mac, src_mac, 6);
    motor->last_update_time = current_time;
    motor->packet_count++;
    motor->fresh = 1;
    
    // Packet loss calculation (simple sequential - ESP32 increments by 1)
    // Gateway forwards the actual ESP32 sequence numbers (which increment by 1, not 256)
    // This is different from raw socket which sees 256-increment due to ESP-NOW framing
    if (motor->seq_initialized) {
        uint16_t expected = (motor->last_seq_num + 1) & 0xFFFF;  // ✅ Increment by 1
        if (state->seq_num != expected) {
            int diff = ((int)state->seq_num - (int)expected + 65536) % 65536;
            if (diff < 30000) {  // Reasonable range (avoid rollover issues)
                motor->packets_lost += diff;  // ✅ Direct count (no division by 256)
            }
        }
    } else {
        motor->seq_initialized = 1;
    }
    motor->last_seq_num = state->seq_num;
    
    // Simple filtering (can add Kalman here)
    motor->filtered_position = state->position;
    motor->filtered_velocity = state->velocity;
    
    pthread_mutex_unlock(mutex);
    
    // Update jitter and RTT stats (outside motor mutex to avoid contention)
    pthread_mutex_lock(&stats_mutex);
    
    // Jitter calculation (inter-packet arrival time variance)
    if (is_motor1) {
        if (stats.last_rx_time_m1 > 0) {
            double dt = current_time - stats.last_rx_time_m1;
            stats.jitter_sum_m1 += dt;
            stats.jitter_count_m1++;
        }
        stats.last_rx_time_m1 = current_time;
        
        // RTT calculation (if we recently sent a command)
        if (stats.last_command_time_m1 > 0) {
            double rtt_ms = (current_time - stats.last_command_time_m1) * 1000.0;
            if (rtt_ms >= 0 && rtt_ms < 1000) {  // Sanity check
                stats.rtt_sum_ms += rtt_ms;
                stats.rtt_count++;
                if (stats.rtt_count == 1 || rtt_ms < stats.rtt_min_ms) stats.rtt_min_ms = rtt_ms;
                if (stats.rtt_count == 1 || rtt_ms > stats.rtt_max_ms) stats.rtt_max_ms = rtt_ms;
                stats.last_command_time_m1 = 0;  // Reset
            }
        }
    } else {
        if (stats.last_rx_time_m2 > 0) {
            double dt = current_time - stats.last_rx_time_m2;
            stats.jitter_sum_m2 += dt;
            stats.jitter_count_m2++;
        }
        stats.last_rx_time_m2 = current_time;
        
        // RTT calculation
        if (stats.last_command_time_m2 > 0) {
            double rtt_ms = (current_time - stats.last_command_time_m2) * 1000.0;
            if (rtt_ms >= 0 && rtt_ms < 1000) {
                stats.rtt_sum_ms += rtt_ms;
                stats.rtt_count++;
                if (stats.rtt_count == 1 || rtt_ms < stats.rtt_min_ms) stats.rtt_min_ms = rtt_ms;
                if (stats.rtt_count == 1 || rtt_ms > stats.rtt_max_ms) stats.rtt_max_ms = rtt_ms;
                stats.last_command_time_m2 = 0;
            }
        }
    }
    
    pthread_mutex_unlock(&stats_mutex);
}

//=============================================================================
// RX THREAD - Reads from serial gateway
//=============================================================================

void *rx_thread_func(void *arg) {
    printf("[RX Thread] Started\n");
    
    uint8_t buffer[256];
    int buffer_pos = 0;
    
    while (running) {
        // Read one byte at a time (could be optimized with larger reads)
        uint8_t byte;
        ssize_t n = read(serial_fd, &byte, 1);
        
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            perror("[RX Thread] read error");
            break;
        }
        
        if (n == 0) continue;  // No data
        
        // Look for newline delimiter
        if (byte == '\n') {
            // Should have 6 (MAC) + 24 (MotorState) = 30 bytes
            if (buffer_pos == 30) {
                // Extract MAC and state
                uint8_t src_mac[6];
                MotorState state;
                
                memcpy(src_mac, buffer, 6);
                memcpy(&state, buffer + 6, 24);
                
                pthread_mutex_lock(&stats_mutex);
                stats.total_packets_rx++;
                stats.bytes_rx += 30;  // Track throughput
                pthread_mutex_unlock(&stats_mutex);
                
                double current_time = get_time_seconds();
                
                // Route to motors
                if (mac_equals(src_mac, MOTOR1_MAC)) {
                    process_motor_packet(&motor1_data, &state, src_mac, current_time);
                    pthread_mutex_lock(&stats_mutex);
                    stats.packets_routed_m1++;
                    pthread_mutex_unlock(&stats_mutex);
                } else if (mac_equals(src_mac, MOTOR2_MAC)) {
                    process_motor_packet(&motor2_data, &state, src_mac, current_time);
                    pthread_mutex_lock(&stats_mutex);
                    stats.packets_routed_m2++;
                    pthread_mutex_unlock(&stats_mutex);
                } else {
                    pthread_mutex_lock(&stats_mutex);
                    stats.packets_unknown_motor++;
                    pthread_mutex_unlock(&stats_mutex);
                }
            } else {
                pthread_mutex_lock(&stats_mutex);
                stats.parse_errors++;
                pthread_mutex_unlock(&stats_mutex);
            }
            
            buffer_pos = 0;
        } else {
            if (buffer_pos < sizeof(buffer)) {
                buffer[buffer_pos++] = byte;
            } else {
                // Buffer overflow
                buffer_pos = 0;
                pthread_mutex_lock(&stats_mutex);
                stats.parse_errors++;
                pthread_mutex_unlock(&stats_mutex);
            }
        }
    }
    
    printf("[RX Thread] Stopped\n");
    return NULL;
}

//=============================================================================
// CONTROL THREAD
//=============================================================================

void *control_thread_func(void *arg) {
    struct timespec loop_interval;
    loop_interval.tv_sec = 0;
    loop_interval.tv_nsec = (1000000000LL / CONTROL_LOOP_HZ);
    
    struct timespec next_wakeup;
    clock_gettime(CLOCK_MONOTONIC, &next_wakeup);
    
    printf("[Control Thread] Started at %d Hz\n", CONTROL_LOOP_HZ);
    
    while (running) {
        double current_time = get_time_seconds();
        
        // Lock both motors
        pthread_mutex_lock(&motor1_mutex);
        pthread_mutex_lock(&motor2_mutex);
        
        // Check if we have fresh data
        if (motor1_data.fresh && motor2_data.fresh) {
            // Simple bilateral control: each motor follows the other's position
            double pos1 = motor1_data.filtered_position;
            double pos2 = motor2_data.filtered_position;
            
            // Calculate torques (simple position-based coupling)
            double error1 = pos2 - pos1;  // Motor1 should follow Motor2
            double error2 = pos1 - pos2;  // Motor2 should follow Motor1
            
            double torque1 = KP * error1 - KD * motor1_data.filtered_velocity - DAMPING * motor1_data.filtered_velocity;
            double torque2 = KP * error2 - KD * motor2_data.filtered_velocity - DAMPING * motor2_data.filtered_velocity;
            
            // Clamp torques
            if (torque1 > TORQUE_CLAMP) torque1 = TORQUE_CLAMP;
            if (torque1 < -TORQUE_CLAMP) torque1 = -TORQUE_CLAMP;
            if (torque2 > TORQUE_CLAMP) torque2 = TORQUE_CLAMP;
            if (torque2 < -TORQUE_CLAMP) torque2 = -TORQUE_CLAMP;
            
            // Create commands
            MotorCommand cmd1 = {
                .motor_id = MOTOR_ID_1,
                .torque = torque1,
                .position = pos2,  // Target position
                .timestamp = current_time * 1e6
            };
            
            MotorCommand cmd2 = {
                .motor_id = MOTOR_ID_2,
                .torque = torque2,
                .position = pos1,  // Target position
                .timestamp = current_time * 1e6
            };
            
            // Track position/velocity errors for quality metrics
            pthread_mutex_lock(&stats_mutex);
            stats.position_error_sum += fabs(error1);
            stats.position_error_count++;
            stats.velocity_error_sum += fabs(motor1_data.filtered_velocity - motor2_data.filtered_velocity);
            stats.velocity_error_count++;
            pthread_mutex_unlock(&stats_mutex);
            
            // Mark data as no longer fresh
            motor1_data.fresh = 0;
            motor2_data.fresh = 0;
            
            pthread_mutex_unlock(&motor2_mutex);
            pthread_mutex_unlock(&motor1_mutex);
            
            // Send commands via gateway and track RTT
            double send_time = current_time;
            
            if (send_command(MOTOR1_MAC, &cmd1) == 0) {
                pthread_mutex_lock(&stats_mutex);
                stats.commands_sent_m1++;
                stats.bytes_tx += 31;  // 6 (MAC) + 24 (command) + 1 (newline)
                stats.last_command_time_m1 = send_time;  // For RTT calculation
                pthread_mutex_unlock(&stats_mutex);
            } else {
                pthread_mutex_lock(&stats_mutex);
                stats.commands_failed++;
                pthread_mutex_unlock(&stats_mutex);
            }
            
            if (send_command(MOTOR2_MAC, &cmd2) == 0) {
                pthread_mutex_lock(&stats_mutex);
                stats.commands_sent_m2++;
                stats.bytes_tx += 31;
                stats.last_command_time_m2 = send_time;
                pthread_mutex_unlock(&stats_mutex);
            } else {
                pthread_mutex_lock(&stats_mutex);
                stats.commands_failed++;
                pthread_mutex_unlock(&stats_mutex);
            }
        } else {
            pthread_mutex_unlock(&motor2_mutex);
            pthread_mutex_unlock(&motor1_mutex);
        }
        
        // Sleep until next iteration
        next_wakeup.tv_nsec += loop_interval.tv_nsec;
        if (next_wakeup.tv_nsec >= 1000000000LL) {
            next_wakeup.tv_nsec -= 1000000000LL;
            next_wakeup.tv_sec++;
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
    while (running) {
        sleep(1);
        
        double current_time = get_time_seconds();
        double elapsed = current_time - stats.start_time;
        
        pthread_mutex_lock(&stats_mutex);
        pthread_mutex_lock(&motor1_mutex);
        pthread_mutex_lock(&motor2_mutex);
        
        // Calculate average metrics
        double avg_pos_error = (stats.position_error_count > 0) ? 
            (stats.position_error_sum / stats.position_error_count) : 0.0;
        double avg_vel_error = (stats.velocity_error_count > 0) ?
            (stats.velocity_error_sum / stats.velocity_error_count) : 0.0;
        double avg_rtt_ms = (stats.rtt_count > 0) ? (stats.rtt_sum_ms / stats.rtt_count) : 0.0;
        
        // Calculate jitter (standard deviation of inter-packet arrival time)
        double avg_jitter_m1_ms = (stats.jitter_count_m1 > 0) ? 
            (stats.jitter_sum_m1 / stats.jitter_count_m1) * 1000.0 : 0.0;
        double avg_jitter_m2_ms = (stats.jitter_count_m2 > 0) ?
            (stats.jitter_sum_m2 / stats.jitter_count_m2) * 1000.0 : 0.0;
        
        // Calculate throughput
        double rx_kbps = (elapsed > 0) ? (stats.bytes_rx * 8.0 / 1000.0) / elapsed : 0.0;
        double tx_kbps = (elapsed > 0) ? (stats.bytes_tx * 8.0 / 1000.0) / elapsed : 0.0;
        
        // Calculate packet loss rate
        double loss_rate_m1 = 0.0, loss_rate_m2 = 0.0;
        if (motor1_data.packet_count + motor1_data.packets_lost > 0) {
            loss_rate_m1 = 100.0 * motor1_data.packets_lost / 
                (motor1_data.packet_count + motor1_data.packets_lost);
        }
        if (motor2_data.packet_count + motor2_data.packets_lost > 0) {
            loss_rate_m2 = 100.0 * motor2_data.packets_lost / 
                (motor2_data.packet_count + motor2_data.packets_lost);
        }
        
        // Status output (matching bilateral_teleop_full_c.c format)
        printf("[%.0f] RX: %lu (M1:%lu M2:%lu) TX: %lu+%lu Errors: %lu PosErr: %.4f rad VelErr: %.4f rad/s RTT: %.2f ms\n",
            elapsed,
            stats.total_packets_rx,
            stats.packets_routed_m1,
            stats.packets_routed_m2,
            stats.commands_sent_m1,
            stats.commands_sent_m2,
            stats.parse_errors,
            avg_pos_error,
            avg_vel_error,
            avg_rtt_ms
        );
        
        // Detailed status every 5 seconds
        static int status_count = 0;
        if (++status_count % 5 == 0) {
            printf("\n");
            printf("┌─────────────────────────────────────────────────────────────────┐\n");
            printf("│ GATEWAY ARCHITECTURE STATUS                                     │\n");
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
            printf("│   Lost:            %8lu (%.2f%%)                              │\n", 
                   motor1_data.packets_lost, loss_rate_m1);
            printf("│   Position:        %.4f rad (%.2f deg)                         │\n",
                   motor1_data.filtered_position,
                   motor1_data.filtered_position * 180.0 / M_PI);
            printf("│   Velocity:        %.4f rad/s                                  │\n", motor1_data.filtered_velocity);
            printf("│   Jitter:          %.3f ms                                     │\n", avg_jitter_m1_ms);
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Motor 2:                                                        │\n");
            printf("│   Packets:         %8lu                                       │\n", motor2_data.packet_count);
            printf("│   Lost:            %8lu (%.2f%%)                              │\n", 
                   motor2_data.packets_lost, loss_rate_m2);
            printf("│   Position:        %.4f rad (%.2f deg)                         │\n",
                   motor2_data.filtered_position,
                   motor2_data.filtered_position * 180.0 / M_PI);
            printf("│   Velocity:        %.4f rad/s                                  │\n", motor2_data.filtered_velocity);
            printf("│   Jitter:          %.3f ms                                     │\n", avg_jitter_m2_ms);
            printf("├─────────────────────────────────────────────────────────────────┤\n");
            printf("│ Control & Performance:                                          │\n");
            printf("│   Commands Sent:   %8lu (M1) + %8lu (M2)                  │\n", 
                   stats.commands_sent_m1, stats.commands_sent_m2);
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
            printf("│ Throughput:                                                     │\n");
            printf("│   RX:              %.2f kbps                                    │\n", rx_kbps);
            printf("│   TX:              %.2f kbps                                    │\n", tx_kbps);
            printf("└─────────────────────────────────────────────────────────────────┘\n");
            printf("\n");
        }
        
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
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <serial_device>\n", argv[0]);
        fprintf(stderr, "Example: %s /dev/ttyUSB0\n", argv[0]);
        return 1;
    }
    
    const char *serial_device = argv[1];
    
    printf("======================================================================\n");
    printf("Gateway-Based Bilateral Teleoperation Control\n");
    printf("======================================================================\n");
    printf("Serial Device: %s\n", serial_device);
    printf("Control Rate: %d Hz\n", CONTROL_LOOP_HZ);
    printf("======================================================================\n\n");
    
    // Open serial port
    serial_fd = open_serial_port(serial_device);
    if (serial_fd < 0) {
        return 1;
    }
    printf("✅ Serial port opened\n");
    
    // Initialize statistics
    stats.start_time = get_time_seconds();
    stats.rtt_min_ms = 999999.0;
    stats.rtt_max_ms = 0.0;
    
    // Setup signal handlers
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Start threads
    pthread_t rx_thread, control_thread, status_thread;
    
    pthread_create(&rx_thread, NULL, rx_thread_func, NULL);
    pthread_create(&control_thread, NULL, control_thread_func, NULL);
    pthread_create(&status_thread, NULL, status_thread_func, NULL);
    
    printf("✅ All threads started\n");
    printf("✅ System ready. Press Ctrl+C to stop.\n\n");
    
    // Wait for threads
    pthread_join(rx_thread, NULL);
    pthread_join(control_thread, NULL);
    pthread_join(status_thread, NULL);
    
    // Cleanup
    close(serial_fd);
    
    printf("\nShutdown complete.\n");
    return 0;
}
