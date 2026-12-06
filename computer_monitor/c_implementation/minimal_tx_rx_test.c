/**
 * Minimal TX/RX Collision Test
 * 
 * Purpose: Test if packet collisions between simultaneous TX and RX
 *          are causing the observed 30% packet loss.
 * 
 * Test Modes:
 * 1. TX_ONLY: Only send packets out (PC → ESP32)
 * 2. RX_ONLY: Only receive packets (ESP32 → PC)
 * 3. BASIC_PID: Simple bidirectional with basic PID (Ben Katz style)
 * 
 * Usage:
 *   ./minimal_tx_rx_test <mode> <motor_id>
 *   mode: tx_only, rx_only, or pid
 *   motor_id: 1 or 2
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include <sys/socket.h>
#include <linux/if_packet.h>
#include <net/ethernet.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <pthread.h>

// ESP-NOW constants
#define ESP_NOW_ETH_TYPE 0x4e4f  // 'NO' in hex
#define ESPNOW_DATA_LEN 250

// Motor packet structure (from Ben Katz paper / your system)
#pragma pack(push, 1)
typedef struct {
    uint8_t motor_id;
    float position;
    float velocity;
    float torque;
    uint16_t seq_num;
} MotorPacket;
#pragma pack(pop)

// Test mode enum
typedef enum {
    MODE_TX_ONLY,
    MODE_RX_ONLY,
    MODE_BASIC_PID
} TestMode;

// Global state
static volatile int running = 1;
static int raw_sock = -1;
static TestMode test_mode;
static int target_motor_id;

// MAC addresses
static uint8_t esp32_motor1_mac[6] = {0x34, 0x85, 0x18, 0x92, 0xB0, 0xD8};
static uint8_t esp32_motor2_mac[6] = {0xB0, 0xA7, 0x32, 0x2C, 0xF9, 0x50};
static uint8_t pc_mac[6] = {0x9c, 0x2d, 0xcd, 0x18, 0x46, 0x9a};

// Statistics
static struct {
    uint64_t tx_sent;
    uint64_t tx_errors;
    uint64_t rx_received;
    uint64_t rx_parse_errors;
    uint64_t rx_wrong_motor;
    uint16_t last_seq_rx;
    uint32_t rx_seq_gaps;
} stats = {0};

// PID state (simple proportional control for basic test)
static struct {
    float target_position;
    float kp;
    float current_position;
    float current_velocity;
    float current_torque;
} pid_state = {
    .target_position = 0.0f,
    .kp = 1.0f,  // Simple proportional gain
    .current_position = 0.0f,
    .current_velocity = 0.0f,
    .current_torque = 0.0f
};

// Signal handler
void signal_handler(int signo) {
    if (signo == SIGINT) {
        printf("\n\n=== Test Interrupted ===\n");
        running = 0;
    }
}

// Get monotonic time in microseconds
uint64_t get_time_us() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

// Print statistics
void print_stats() {
    printf("\n=== Test Statistics ===\n");
    printf("Mode: ");
    switch (test_mode) {
        case MODE_TX_ONLY: printf("TX ONLY\n"); break;
        case MODE_RX_ONLY: printf("RX ONLY\n"); break;
        case MODE_BASIC_PID: printf("BASIC PID\n"); break;
    }
    printf("Target Motor: %d\n\n", target_motor_id);
    
    if (test_mode != MODE_RX_ONLY) {
        printf("TX Statistics:\n");
        printf("  Packets Sent:   %lu\n", stats.tx_sent);
        printf("  TX Errors:      %lu\n", stats.tx_errors);
        if (stats.tx_sent > 0) {
            printf("  TX Success Rate: %.2f%%\n", 
                   100.0 * (stats.tx_sent - stats.tx_errors) / stats.tx_sent);
        }
        printf("\n");
    }
    
    if (test_mode != MODE_TX_ONLY) {
        printf("RX Statistics:\n");
        printf("  Packets Received: %lu\n", stats.rx_received);
        printf("  Parse Errors:     %lu\n", stats.rx_parse_errors);
        printf("  Wrong Motor ID:   %lu\n", stats.rx_wrong_motor);
        printf("  Sequence Gaps:    %u\n", stats.rx_seq_gaps);
        if (stats.rx_received > 0) {
            float packet_loss = 100.0 * stats.rx_seq_gaps / (float)(stats.rx_received + stats.rx_seq_gaps);
            printf("  Packet Loss:      %.2f%% (based on sequence gaps)\n", packet_loss);
        }
        printf("\n");
    }
    
    if (test_mode == MODE_BASIC_PID) {
        printf("PID State:\n");
        printf("  Target Position:  %.3f rad\n", pid_state.target_position);
        printf("  Current Position: %.3f rad\n", pid_state.current_position);
        printf("  Current Velocity: %.3f rad/s\n", pid_state.current_velocity);
        printf("  Current Torque:   %.3f Nm\n", pid_state.current_torque);
    }
}

// Initialize raw socket
int init_raw_socket(const char *iface) {
    int sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (sock < 0) {
        perror("socket");
        return -1;
    }
    
    // Get interface index
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, iface, IFNAMSIZ - 1);
    if (ioctl(sock, SIOCGIFINDEX, &ifr) < 0) {
        perror("ioctl SIOCGIFINDEX");
        close(sock);
        return -1;
    }
    
    // Bind to interface
    struct sockaddr_ll sll;
    memset(&sll, 0, sizeof(sll));
    sll.sll_family = AF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_protocol = htons(ETH_P_ALL);
    
    if (bind(sock, (struct sockaddr *)&sll, sizeof(sll)) < 0) {
        perror("bind");
        close(sock);
        return -1;
    }
    
    printf("Raw socket initialized on %s (ifindex=%d)\n", iface, ifr.ifr_ifindex);
    return sock;
}

// Send packet to ESP32
int send_packet(uint8_t motor_id, float position, float velocity, float torque, uint16_t seq) {
    uint8_t *dest_mac = (motor_id == 1) ? esp32_motor1_mac : esp32_motor2_mac;
    
    // Build Ethernet frame
    uint8_t frame[ETH_FRAME_LEN];
    memset(frame, 0, sizeof(frame));
    
    // Ethernet header
    memcpy(frame, dest_mac, 6);           // Destination MAC
    memcpy(frame + 6, pc_mac, 6);         // Source MAC
    *(uint16_t *)(frame + 12) = htons(ESP_NOW_ETH_TYPE);  // EtherType
    
    // ESP-NOW payload
    MotorPacket pkt = {
        .motor_id = motor_id,
        .position = position,
        .velocity = velocity,
        .torque = torque,
        .seq_num = seq
    };
    
    memcpy(frame + 14, &pkt, sizeof(MotorPacket));
    
    // Send frame
    ssize_t sent = send(raw_sock, frame, 14 + sizeof(MotorPacket), 0);
    if (sent < 0) {
        stats.tx_errors++;
        return -1;
    }
    
    stats.tx_sent++;
    return 0;
}

// Parse received packet
int parse_packet(const uint8_t *data, size_t len, MotorPacket *pkt) {
    if (len < 14 + sizeof(MotorPacket)) {
        return -1;  // Too small
    }
    
    // Check EtherType
    uint16_t eth_type = ntohs(*(uint16_t *)(data + 12));
    if (eth_type != ESP_NOW_ETH_TYPE) {
        return -1;  // Not ESP-NOW
    }
    
    // Check source MAC (should be from target ESP32)
    uint8_t *expected_mac = (target_motor_id == 1) ? esp32_motor1_mac : esp32_motor2_mac;
    if (memcmp(data + 6, expected_mac, 6) != 0) {
        return -1;  // Not from target ESP32
    }
    
    // Extract payload
    memcpy(pkt, data + 14, sizeof(MotorPacket));
    
    // Check motor ID
    if (pkt->motor_id != target_motor_id) {
        stats.rx_wrong_motor++;
        return -1;
    }
    
    return 0;
}

// RX thread (for RX_ONLY and BASIC_PID modes)
void *rx_thread(void *arg) {
    uint8_t buffer[ETH_FRAME_LEN];
    
    printf("RX thread started\n");
    
    while (running) {
        ssize_t len = recv(raw_sock, buffer, sizeof(buffer), 0);
        if (len < 0) {
            if (errno == EINTR) continue;
            perror("recv");
            break;
        }
        
        MotorPacket pkt;
        if (parse_packet(buffer, len, &pkt) == 0) {
            stats.rx_received++;
            
            // Check for sequence gaps
            if (stats.rx_received > 1) {
                uint16_t expected_seq = stats.last_seq_rx + 1;
                if (pkt.seq_num != expected_seq) {
                    uint16_t gap = pkt.seq_num - expected_seq;
                    stats.rx_seq_gaps += gap;
                }
            }
            stats.last_seq_rx = pkt.seq_num;
            
            // Update PID state if in PID mode
            if (test_mode == MODE_BASIC_PID) {
                pid_state.current_position = pkt.position;
                pid_state.current_velocity = pkt.velocity;
                pid_state.current_torque = pkt.torque;
            }
        } else {
            stats.rx_parse_errors++;
        }
    }
    
    printf("RX thread exiting\n");
    return NULL;
}

// TX thread (for TX_ONLY and BASIC_PID modes)
void *tx_thread(void *arg) {
    uint16_t seq = 0;
    uint64_t loop_count = 0;
    
    printf("TX thread started\n");
    
    while (running) {
        float cmd_position = 0.0f;
        float cmd_velocity = 0.0f;
        float cmd_torque = 0.0f;
        
        if (test_mode == MODE_BASIC_PID) {
            // Simple proportional control (Ben Katz style)
            float error = pid_state.target_position - pid_state.current_position;
            cmd_torque = pid_state.kp * error;
            
            // Limit torque
            if (cmd_torque > 5.0f) cmd_torque = 5.0f;
            if (cmd_torque < -5.0f) cmd_torque = -5.0f;
        } else {
            // TX_ONLY mode: send zero commands
            cmd_torque = 0.0f;
        }
        
        send_packet(target_motor_id, cmd_position, cmd_velocity, cmd_torque, seq);
        seq++;
        
        // Sleep to maintain ~1kHz (1000 us)
        usleep(1000);
        
        loop_count++;
        if (loop_count % 1000 == 0 && test_mode == MODE_BASIC_PID) {
            printf("PID: pos=%.3f, vel=%.3f, torque_cmd=%.3f, seq=%u\r",
                   pid_state.current_position, pid_state.current_velocity, 
                   cmd_torque, seq);
            fflush(stdout);
        }
    }
    
    printf("\nTX thread exiting\n");
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        printf("Usage: %s <mode> <motor_id>\n", argv[0]);
        printf("  mode: tx_only, rx_only, or pid\n");
        printf("  motor_id: 1 or 2\n");
        return 1;
    }
    
    // Parse mode
    if (strcmp(argv[1], "tx_only") == 0) {
        test_mode = MODE_TX_ONLY;
    } else if (strcmp(argv[1], "rx_only") == 0) {
        test_mode = MODE_RX_ONLY;
    } else if (strcmp(argv[1], "pid") == 0) {
        test_mode = MODE_BASIC_PID;
    } else {
        printf("Invalid mode: %s\n", argv[1]);
        return 1;
    }
    
    // Parse motor ID
    target_motor_id = atoi(argv[2]);
    if (target_motor_id != 1 && target_motor_id != 2) {
        printf("Invalid motor_id: %d (must be 1 or 2)\n", target_motor_id);
        return 1;
    }
    
    printf("=== Minimal TX/RX Collision Test ===\n");
    printf("Mode: ");
    switch (test_mode) {
        case MODE_TX_ONLY: printf("TX ONLY (send packets only)\n"); break;
        case MODE_RX_ONLY: printf("RX ONLY (receive packets only)\n"); break;
        case MODE_BASIC_PID: printf("BASIC PID (bidirectional)\n"); break;
    }
    printf("Target Motor: %d\n", target_motor_id);
    printf("Press Ctrl+C to stop and see statistics\n\n");
    
    // Setup signal handler
    signal(SIGINT, signal_handler);
    
    // Initialize raw socket
    raw_sock = init_raw_socket("wlp2s0");
    if (raw_sock < 0) {
        return 1;
    }
    
    // Create threads based on mode
    pthread_t rx_tid, tx_tid;
    
    if (test_mode == MODE_RX_ONLY) {
        // RX only
        pthread_create(&rx_tid, NULL, rx_thread, NULL);
        pthread_join(rx_tid, NULL);
    } else if (test_mode == MODE_TX_ONLY) {
        // TX only
        pthread_create(&tx_tid, NULL, tx_thread, NULL);
        pthread_join(tx_tid, NULL);
    } else {
        // BASIC_PID: both TX and RX
        pthread_create(&rx_tid, NULL, rx_thread, NULL);
        pthread_create(&tx_tid, NULL, tx_thread, NULL);
        pthread_join(rx_tid, NULL);
        pthread_join(tx_tid, NULL);
    }
    
    // Cleanup
    close(raw_sock);
    
    // Print final statistics
    print_stats();
    
    return 0;
}
