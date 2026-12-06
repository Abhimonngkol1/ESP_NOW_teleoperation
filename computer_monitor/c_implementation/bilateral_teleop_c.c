/*
 * Bilateral Teleoperation Control - C Implementation
 * Using Linux-ESPNOW for high-performance ESP-NOW communication
 * 
 * Based on:
 * - https://github.com/thomasfla/Linux-ESPNOW
 * - Original monitor_with_metrics.py
 * 
 * This replaces Python/Scapy with C/raw sockets for ~10x better performance
 * 
 * Compile: gcc -o bilateral_teleop_c bilateral_teleop_c.c -O3 -Wall -lm
 * Run: sudo ./bilateral_teleop_c wlp1s0
 */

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

// Network headers
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/if_arp.h>
#include <linux/filter.h>

//=============================================================================
// CONFIGURATION
//=============================================================================

#define MAX_PACKET_LEN 1000
#define CONTROL_LOOP_HZ 200  // Control loop frequency (was 200Hz in Python)
#define PRINT_INTERVAL_SEC 1.0  // How often to print status

// ESP32 addresses (broadcast for now)
static uint8_t MOTOR1_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};  // Broadcast
static uint8_t MOTOR2_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};  // Broadcast

// BPF filter for ESP-NOW packets (same as receiver)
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

// Motor state from ESP32 (24 bytes)
typedef struct __attribute__((packed)) {
    uint32_t timestamp_us;
    float position;      // rad
    float velocity;      // rad/s
    float torque;        // Nm
    float temperature;   // °C
    uint32_t error_code;
} MotorState;

// Control command to ESP32 (12 bytes)
typedef struct __attribute__((packed)) {
    uint32_t timestamp_us;
    float torque_command;  // Nm
    uint32_t control_mode; // 0=torque, 1=position, 2=velocity
} ControlCommand;

// Motor data with metadata
typedef struct {
    MotorState state;
    uint8_t mac[6];
    double last_update_time;
    uint64_t packet_count;
    int fresh;  // 1 if data is fresh, 0 if stale
} MotorData;

// Statistics
typedef struct {
    uint64_t total_packets_rx;
    uint64_t motor1_packets_rx;
    uint64_t motor2_packets_rx;
    uint64_t parse_errors;
    uint64_t commands_sent;
    double start_time;
} Statistics;

//=============================================================================
// GLOBAL VARIABLES
//=============================================================================

static volatile int running = 1;
static MotorData motor1_data = {0};
static MotorData motor2_data = {0};
static Statistics stats = {0};
static int sock_rx = -1;  // Receive socket
static int sock_tx = -1;  // Transmit socket
static char *interface_name = NULL;

//=============================================================================
// UTILITY FUNCTIONS
//=============================================================================

void signal_handler(int sig) {
    (void)sig;
    running = 0;
}

double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

uint32_t get_time_microseconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000000 + ts.tv_nsec / 1000);
}

void print_mac(uint8_t *mac) {
    printf("%02X:%02X:%02X:%02X:%02X:%02X", 
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

//=============================================================================
// ESP-NOW PACKET PARSING
//=============================================================================

void extract_mac(uint8_t *packet, int radiotap_len, uint8_t *mac) {
    memcpy(mac, packet + radiotap_len + 10, 6);
}

int parse_espnow_packet(uint8_t *packet, int len, MotorState *state, uint8_t *src_mac) {
    int radiotap_len = packet[2] | (packet[3] << 8);
    
    if (radiotap_len < 0 || radiotap_len > len - 50) {
        return -1;
    }
    
    extract_mac(packet, radiotap_len, src_mac);
    
    // ESP-NOW payload offset
    int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;
    
    if (data_offset + (int)sizeof(MotorState) > len) {
        return -2;
    }
    
    memcpy(state, packet + data_offset, sizeof(MotorState));
    return 0;
}

//=============================================================================
// ESP-NOW PACKET SENDING
//=============================================================================

// Build ESP-NOW packet (based on wifiRawSender)
int build_espnow_packet(uint8_t *dest_mac, uint8_t *payload, int payload_len, uint8_t *packet_out) {
    // Radiotap header (38 bytes) + 802.11 header (24 bytes) + ESP-NOW vendor specific (10 bytes)
    // Total header: 72 bytes before payload
    
    // This is a simplified version - you may need to adjust based on your specific needs
    // For now, we'll use a minimal packet structure
    
    // Radiotap header (minimal 8 bytes)
    packet_out[0] = 0x00;  // Version
    packet_out[1] = 0x00;
    packet_out[2] = 0x08;  // Header length (8 bytes)
    packet_out[3] = 0x00;
    packet_out[4] = 0x00;  // Present flags
    packet_out[5] = 0x00;
    packet_out[6] = 0x00;
    packet_out[7] = 0x00;
    
    int offset = 8;
    
    // 802.11 Management frame header (24 bytes)
    packet_out[offset++] = 0xd0;  // Type 0 (management), Subtype 13 (action)
    packet_out[offset++] = 0x00;  // Flags
    packet_out[offset++] = 0x00;  // Duration
    packet_out[offset++] = 0x00;
    
    // Destination MAC (6 bytes)
    memcpy(&packet_out[offset], dest_mac, 6);
    offset += 6;
    
    // Source MAC - use interface MAC (for now, use broadcast)
    uint8_t src_mac[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    memcpy(&packet_out[offset], src_mac, 6);
    offset += 6;
    
    // BSSID (6 bytes) - broadcast
    memset(&packet_out[offset], 0xFF, 6);
    offset += 6;
    
    // Sequence control (2 bytes)
    packet_out[offset++] = 0x00;
    packet_out[offset++] = 0x00;
    
    // ESP-NOW vendor specific action frame
    packet_out[offset++] = 0x7f;  // Category: Vendor Specific
    packet_out[offset++] = 0x18;  // OUI: 18:fe:34 (Espressif)
    packet_out[offset++] = 0xfe;
    packet_out[offset++] = 0x34;
    
    // Element ID and length
    packet_out[offset++] = 0xdd;  // Element ID: Vendor Specific
    packet_out[offset++] = (uint8_t)(payload_len + 7);  // Length
    
    // OUI again
    packet_out[offset++] = 0x18;
    packet_out[offset++] = 0xfe;
    packet_out[offset++] = 0x34;
    
    // Type and version
    packet_out[offset++] = 0x04;  // ESP-NOW type
    
    // Random value (4 bytes) - for packet identification
    uint32_t random_val = (uint32_t)get_time_microseconds();
    memcpy(&packet_out[offset], &random_val, 4);
    offset += 4;
    
    // Copy payload
    memcpy(&packet_out[offset], payload, payload_len);
    offset += payload_len;
    
    return offset;
}

int send_control_command(float torque1, float torque2) {
    ControlCommand cmd;
    uint8_t packet[MAX_PACKET_LEN];
    int packet_len;
    
    // Send command to Motor 1
    cmd.timestamp_us = get_time_microseconds();
    cmd.torque_command = torque1;
    cmd.control_mode = 0;  // Torque mode
    
    packet_len = build_espnow_packet(MOTOR1_MAC, (uint8_t*)&cmd, sizeof(cmd), packet);
    
    if (sendto(sock_tx, packet, packet_len, 0, NULL, 0) < 0) {
        perror("Failed to send to Motor 1");
        return -1;
    }
    
    // Send command to Motor 2
    cmd.timestamp_us = get_time_microseconds();
    cmd.torque_command = torque2;
    
    packet_len = build_espnow_packet(MOTOR2_MAC, (uint8_t*)&cmd, sizeof(cmd), packet);
    
    if (sendto(sock_tx, packet, packet_len, 0, NULL, 0) < 0) {
        perror("Failed to send to Motor 2");
        return -1;
    }
    
    stats.commands_sent++;
    return 0;
}

//=============================================================================
// SOCKET CREATION
//=============================================================================

int create_rx_socket(char *dev, struct sock_fprog *bpf) {
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi;

    bzero(&sll, sizeof(sll));
    bzero(&ifr, sizeof(ifr));

    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd == -1) {
        perror("Failed to create RX socket");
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
    sll.sll_pkttype = PACKET_OTHERHOST;

    if (bind(fd, (struct sockaddr *)&sll, sizeof(sll)) == -1) {
        perror("Failed to bind RX socket");
        close(fd);
        return -1;
    }

    if (setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf)) == -1) {
        perror("Failed to attach BPF filter");
        close(fd);
        return -1;
    }

    // Set non-blocking mode
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    return fd;
}

int create_tx_socket(char *dev) {
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi;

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
        perror("Failed to get interface index");
        close(fd);
        return -1;
    }

    sll.sll_family = PF_PACKET;
    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_hatype = ARPHRD_ETHER;
    sll.sll_pkttype = PACKET_OTHERHOST;
    sll.sll_halen = ETH_ALEN;
    memset(sll.sll_addr, 0xFF, 6);  // Broadcast

    if (bind(fd, (struct sockaddr *)&sll, sizeof(sll)) == -1) {
        perror("Failed to bind TX socket");
        close(fd);
        return -1;
    }

    return fd;
}

//=============================================================================
// CONTROL LOGIC
//=============================================================================

void compute_bilateral_control(float *torque1_out, float *torque2_out) {
    // Simple bilateral teleoperation control
    // Motor 1 follows Motor 2, Motor 2 follows Motor 1
    
    double now = get_time_seconds();
    double freshness_threshold = 0.1;  // 100ms
    
    // Check data freshness
    motor1_data.fresh = (now - motor1_data.last_update_time) < freshness_threshold;
    motor2_data.fresh = (now - motor2_data.last_update_time) < freshness_threshold;
    
    if (!motor1_data.fresh || !motor2_data.fresh) {
        // Data is stale, send zero torque for safety
        *torque1_out = 0.0f;
        *torque2_out = 0.0f;
        return;
    }
    
    // Simple position tracking with damping
    float Kp = 1.0f;  // Position gain
    float Kd = 0.1f;  // Damping gain
    
    // Motor 1 tracks Motor 2
    float pos_error1 = motor2_data.state.position - motor1_data.state.position;
    float vel_error1 = motor2_data.state.velocity - motor1_data.state.velocity;
    *torque1_out = Kp * pos_error1 + Kd * vel_error1;
    
    // Motor 2 tracks Motor 1
    float pos_error2 = motor1_data.state.position - motor2_data.state.position;
    float vel_error2 = motor1_data.state.velocity - motor2_data.state.velocity;
    *torque2_out = Kp * pos_error2 + Kd * vel_error2;
    
    // Limit torque
    float max_torque = 1.0f;  // 1 Nm max
    *torque1_out = fmaxf(-max_torque, fminf(max_torque, *torque1_out));
    *torque2_out = fmaxf(-max_torque, fminf(max_torque, *torque2_out));
}

//=============================================================================
// MAIN LOOP
//=============================================================================

void print_status() {
    double elapsed = get_time_seconds() - stats.start_time;
    
    printf("\n========================================\n");
    printf("Status (%.1f seconds)\n", elapsed);
    printf("========================================\n");
    printf("RX Packets:  %lu (%.1f pkt/s)\n", 
           stats.total_packets_rx, stats.total_packets_rx / elapsed);
    printf("  Motor 1:   %lu (%.1f pkt/s) %s\n", 
           stats.motor1_packets_rx, stats.motor1_packets_rx / elapsed,
           motor1_data.fresh ? "✓" : "✗ STALE");
    printf("  Motor 2:   %lu (%.1f pkt/s) %s\n", 
           stats.motor2_packets_rx, stats.motor2_packets_rx / elapsed,
           motor2_data.fresh ? "✓" : "✗ STALE");
    printf("TX Commands: %lu (%.1f cmd/s)\n", 
           stats.commands_sent, stats.commands_sent / elapsed);
    printf("Parse Errors: %lu\n", stats.parse_errors);
    
    if (motor1_data.fresh) {
        printf("\nMotor 1: pos=%.3f vel=%.3f tor=%.3f\n",
               motor1_data.state.position, motor1_data.state.velocity, motor1_data.state.torque);
    }
    if (motor2_data.fresh) {
        printf("Motor 2: pos=%.3f vel=%.3f tor=%.3f\n",
               motor2_data.state.position, motor2_data.state.velocity, motor2_data.state.torque);
    }
    printf("========================================\n");
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: sudo %s <interface>\n", argv[0]);
        fprintf(stderr, "Example: sudo %s wlp1s0\n", argv[0]);
        return 1;
    }

    interface_name = argv[1];
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    stats.start_time = get_time_seconds();
    
    printf("========================================\n");
    printf("Bilateral Teleoperation - C Version\n");
    printf("========================================\n");
    printf("Interface: %s\n", interface_name);
    printf("Control loop: %d Hz\n", CONTROL_LOOP_HZ);
    printf("MotorState size: %lu bytes\n", sizeof(MotorState));
    printf("ControlCommand size: %lu bytes\n", sizeof(ControlCommand));
    printf("\n");

    // Create sockets
    struct sock_fprog bpf = {FILTER_LENGTH, bpfcode};
    sock_rx = create_rx_socket(interface_name, &bpf);
    sock_tx = create_tx_socket(interface_name);
    
    if (sock_rx == -1 || sock_tx == -1) {
        fprintf(stderr, "Failed to create sockets\n");
        return 1;
    }

    printf("✓ RX socket created\n");
    printf("✓ TX socket created\n");
    printf("✓ BPF filter attached\n");
    printf("\nStarting control loop... (Ctrl+C to stop)\n\n");

    uint8_t buff[MAX_PACKET_LEN];
    double last_print = get_time_seconds();
    double loop_interval = 1.0 / CONTROL_LOOP_HZ;
    double next_loop_time = get_time_seconds();
    
    while (running) {
        double loop_start = get_time_seconds();
        
        // Process all available received packets (non-blocking)
        while (1) {
            int len = recvfrom(sock_rx, buff, MAX_PACKET_LEN, MSG_DONTWAIT, NULL, 0);
            
            if (len < 0) {
                break;  // No more packets available
            }
            
            stats.total_packets_rx++;
            
            MotorState state;
            uint8_t src_mac[6];
            
            if (parse_espnow_packet(buff, len, &state, src_mac) == 0) {
                // Successfully parsed - update motor data
                // For now, assume first unique MAC is Motor 1, second is Motor 2
                // TODO: Match by actual MAC addresses once you know them
                
                double now = get_time_seconds();
                
                if (motor1_data.packet_count == 0 || 
                    memcmp(motor1_data.mac, src_mac, 6) == 0) {
                    // Motor 1
                    memcpy(&motor1_data.state, &state, sizeof(MotorState));
                    memcpy(motor1_data.mac, src_mac, 6);
                    motor1_data.last_update_time = now;
                    motor1_data.packet_count++;
                    stats.motor1_packets_rx++;
                } else {
                    // Motor 2
                    memcpy(&motor2_data.state, &state, sizeof(MotorState));
                    memcpy(motor2_data.mac, src_mac, 6);
                    motor2_data.last_update_time = now;
                    motor2_data.packet_count++;
                    stats.motor2_packets_rx++;
                }
            } else {
                stats.parse_errors++;
            }
        }
        
        // Compute control
        float torque1, torque2;
        compute_bilateral_control(&torque1, &torque2);
        
        // Send commands
        send_control_command(torque1, torque2);
        
        // Print status periodically
        if (loop_start - last_print >= PRINT_INTERVAL_SEC) {
            print_status();
            last_print = loop_start;
        }
        
        // Sleep to maintain loop rate
        next_loop_time += loop_interval;
        double sleep_time = next_loop_time - get_time_seconds();
        if (sleep_time > 0) {
            usleep((useconds_t)(sleep_time * 1000000));
        } else {
            next_loop_time = get_time_seconds();  // Reset if we're behind
        }
    }

    printf("\n\nShutting down...\n");
    
    // Send zero torque before exit
    send_control_command(0.0f, 0.0f);
    
    if (sock_rx > 0) close(sock_rx);
    if (sock_tx > 0) close(sock_tx);
    
    print_status();
    
    printf("\nDone.\n");
    return 0;
}
