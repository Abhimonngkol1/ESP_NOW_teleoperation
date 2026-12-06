/*
 * Packet Collision Test Script
 * 
 * Tests three modes to isolate packet collision effects:
 * 1. TX_ONLY: Only send packets (no RX thread)
 * 2. RX_ONLY: Only receive packets (no TX)
 * 3. BASIC_PID: Simple bilateral teleoperation with Ben Katz impedance control
 * 
 * Compile: gcc -o collision_test collision_test.c -lm -pthread
 * Usage: sudo ./collision_test <mode> <interface> <duration_seconds>
 *   mode: tx_only, rx_only, or pid
 *   Example: sudo ./collision_test pid wlp2s0 30
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include <math.h>
#include <sys/socket.h>
#include <linux/if_packet.h>
#include <net/ethernet.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <sys/ioctl.h>

// Test modes
typedef enum {
    MODE_TX_ONLY,
    MODE_RX_ONLY,
    MODE_BASIC_PID
} TestMode;

// ESP-NOW frame structure (matching ESP32 firmware)
#pragma pack(push, 1)
typedef struct {
    uint8_t frame_ctrl[2];
    uint8_t duration[2];
    uint8_t addr1[6];  // Destination
    uint8_t addr2[6];  // Source
    uint8_t addr3[6];  // BSSID
    uint8_t seq_ctrl[2];
} wifi_header_t;

typedef struct {
    uint8_t category_code;
    uint8_t oui[3];
    uint8_t element_id;
    uint8_t length;
    uint8_t oui_type;
    uint8_t version;
} espnow_header_t;

typedef struct {
    uint8_t motor_id;
    float position;
    float velocity;
    float torque;
    uint32_t timestamp_us;
    uint16_t sequence;
    uint8_t checksum;
} __attribute__((packed)) MotorStatusPacket;

typedef struct {
    uint8_t motor_id;
    float torque_cmd;
    uint32_t timestamp_us;
    uint16_t sequence;
    uint8_t checksum;
} __attribute__((packed)) MotorCommandPacket;
#pragma pack(pop)

// ESP32 MAC addresses
uint8_t esp32_motor1_mac[6] = {0x34, 0x85, 0x18, 0x9b, 0xe7, 0x3c};
uint8_t esp32_motor2_mac[6] = {0x34, 0x85, 0x18, 0x91, 0x3c, 0x50};
uint8_t computer_mac[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00}; // Will be set at runtime

// Global state
volatile sig_atomic_t running = 1;
TestMode test_mode;
int sockfd = -1;
char interface_name[IFNAMSIZ];
int test_duration = 30;

// Statistics
typedef struct {
    uint64_t packets_sent;
    uint64_t packets_received;
    uint64_t packets_from_motor1;
    uint64_t packets_from_motor2;
    uint64_t packets_own_tx;
    uint64_t packets_other;
    uint64_t parse_failures;
    uint64_t checksum_failures;
    uint16_t last_seq_motor1;
    uint16_t last_seq_motor2;
    uint64_t seq_gaps_motor1;
    uint64_t seq_gaps_motor2;
    uint64_t lost_packets_motor1;
    uint64_t lost_packets_motor2;
} Statistics;

Statistics stats = {0};
pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;

// Motor state for PID control
typedef struct {
    float position;
    float velocity;
    float torque_feedback;
    float torque_cmd;
    uint32_t last_update_us;
    uint16_t tx_sequence;
    int valid;
} MotorState;

MotorState motor1_state = {0};
MotorState motor2_state = {0};
pthread_mutex_t motor1_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t motor2_mutex = PTHREAD_MUTEX_INITIALIZER;

// Ben Katz impedance control parameters
#define K_SPRING 0.5f    // Spring constant (Nm/rad)
#define B_DAMPING 0.05f  // Damping coefficient (Nm*s/rad)

// Timing
struct timespec start_time;

// Signal handler
void signal_handler(int sig) {
    running = 0;
}

// Get timestamp in microseconds
uint32_t get_timestamp_us() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000) & 0xFFFFFFFF);
}

// Calculate checksum
uint8_t calculate_checksum(const void* data, size_t len) {
    uint8_t checksum = 0;
    const uint8_t* bytes = (const uint8_t*)data;
    for (size_t i = 0; i < len - 1; i++) {
        checksum ^= bytes[i];
    }
    return checksum;
}

// Compare MAC addresses
int mac_equals(const uint8_t* mac1, const uint8_t* mac2) {
    return memcmp(mac1, mac2, 6) == 0;
}

// Print MAC address
void print_mac(const uint8_t* mac) {
    printf("%02x:%02x:%02x:%02x:%02x:%02x", 
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

// Setup raw socket
int setup_raw_socket(const char* interface) {
    int sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (sock < 0) {
        perror("socket");
        return -1;
    }

    // Get interface index
    struct ifreq ifr;
    strncpy(ifr.ifr_name, interface, IFNAMSIZ - 1);
    if (ioctl(sock, SIOCGIFINDEX, &ifr) < 0) {
        perror("SIOCGIFINDEX");
        close(sock);
        return -1;
    }

    // Get MAC address
    if (ioctl(sock, SIOCGIFHWADDR, &ifr) < 0) {
        perror("SIOCGIFHWADDR");
        close(sock);
        return -1;
    }
    memcpy(computer_mac, ifr.ifr_hwaddr.sa_data, 6);
    printf("Computer MAC: ");
    print_mac(computer_mac);
    printf("\n");

    // Bind to interface
    struct sockaddr_ll sll;
    memset(&sll, 0, sizeof(sll));
    sll.sll_family = AF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_protocol = htons(ETH_P_ALL);
    
    if (bind(sock, (struct sockaddr*)&sll, sizeof(sll)) < 0) {
        perror("bind");
        close(sock);
        return -1;
    }

    // Set promiscuous mode
    struct packet_mreq mr;
    memset(&mr, 0, sizeof(mr));
    mr.mr_ifindex = ifr.ifr_ifindex;
    mr.mr_type = PACKET_MR_PROMISC;
    if (setsockopt(sock, SOL_PACKET, PACKET_ADD_MEMBERSHIP, &mr, sizeof(mr)) < 0) {
        perror("setsockopt PACKET_MR_PROMISC");
        close(sock);
        return -1;
    }

    return sock;
}

// Send motor command
int send_motor_command(uint8_t motor_id, float torque_cmd, uint16_t sequence) {
    uint8_t buffer[256];
    
    // WiFi header
    wifi_header_t* wifi_hdr = (wifi_header_t*)buffer;
    memset(wifi_hdr, 0, sizeof(wifi_header_t));
    wifi_hdr->frame_ctrl[0] = 0xd0;  // Action frame
    wifi_hdr->frame_ctrl[1] = 0x00;
    
    // Destination MAC (motor)
    if (motor_id == 1) {
        memcpy(wifi_hdr->addr1, esp32_motor1_mac, 6);
    } else {
        memcpy(wifi_hdr->addr1, esp32_motor2_mac, 6);
    }
    memcpy(wifi_hdr->addr2, computer_mac, 6);  // Source
    memcpy(wifi_hdr->addr3, computer_mac, 6);  // BSSID
    
    // ESP-NOW header
    espnow_header_t* espnow_hdr = (espnow_header_t*)(buffer + sizeof(wifi_header_t));
    espnow_hdr->category_code = 0x7f;
    espnow_hdr->oui[0] = 0x18;
    espnow_hdr->oui[1] = 0xfe;
    espnow_hdr->oui[2] = 0x34;
    espnow_hdr->element_id = 0xdd;
    espnow_hdr->length = sizeof(MotorCommandPacket) + 7;
    espnow_hdr->oui_type = 0x04;
    espnow_hdr->version = 0x01;
    
    // Motor command packet
    MotorCommandPacket* cmd = (MotorCommandPacket*)(buffer + sizeof(wifi_header_t) + sizeof(espnow_header_t));
    cmd->motor_id = motor_id;
    cmd->torque_cmd = torque_cmd;
    cmd->timestamp_us = get_timestamp_us();
    cmd->sequence = sequence;
    cmd->checksum = calculate_checksum(cmd, sizeof(MotorCommandPacket));
    
    size_t total_len = sizeof(wifi_header_t) + sizeof(espnow_header_t) + sizeof(MotorCommandPacket);
    
    ssize_t sent = send(sockfd, buffer, total_len, 0);
    if (sent < 0) {
        return -1;
    }
    
    pthread_mutex_lock(&stats_mutex);
    stats.packets_sent++;
    pthread_mutex_unlock(&stats_mutex);
    
    return 0;
}

// Parse received packet
int parse_motor_status(const uint8_t* packet, size_t len, MotorStatusPacket* status, uint8_t* src_mac) {
    if (len < sizeof(wifi_header_t) + sizeof(espnow_header_t) + sizeof(MotorStatusPacket)) {
        return -1;
    }
    
    wifi_header_t* wifi_hdr = (wifi_header_t*)packet;
    
    // Check if it's an action frame (ESP-NOW)
    if (wifi_hdr->frame_ctrl[0] != 0xd0) {
        return -1;
    }
    
    // Extract source MAC
    memcpy(src_mac, wifi_hdr->addr2, 6);
    
    // Check ESP-NOW header
    espnow_header_t* espnow_hdr = (espnow_header_t*)(packet + sizeof(wifi_header_t));
    if (espnow_hdr->category_code != 0x7f) {
        return -1;
    }
    
    // Extract motor status
    MotorStatusPacket* pkt = (MotorStatusPacket*)(packet + sizeof(wifi_header_t) + sizeof(espnow_header_t));
    
    // Verify checksum
    uint8_t expected = calculate_checksum(pkt, sizeof(MotorStatusPacket));
    if (pkt->checksum != expected) {
        pthread_mutex_lock(&stats_mutex);
        stats.checksum_failures++;
        pthread_mutex_unlock(&stats_mutex);
        return -1;
    }
    
    memcpy(status, pkt, sizeof(MotorStatusPacket));
    return 0;
}

// Ben Katz impedance control
float calculate_impedance_control(float pos_leader, float vel_leader, float pos_follower, float vel_follower) {
    float pos_error = pos_leader - pos_follower;
    float vel_error = vel_leader - vel_follower;
    float torque = K_SPRING * pos_error + B_DAMPING * vel_error;
    
    // Clamp torque
    if (torque > 5.0f) torque = 5.0f;
    if (torque < -5.0f) torque = -5.0f;
    
    return torque;
}

// RX thread
void* rx_thread(void* arg) {
    uint8_t buffer[2048];
    printf("RX thread started\n");
    
    while (running) {
        ssize_t len = recv(sockfd, buffer, sizeof(buffer), 0);
        if (len < 0) {
            if (errno == EINTR) continue;
            perror("recv");
            break;
        }
        
        pthread_mutex_lock(&stats_mutex);
        stats.packets_received++;
        pthread_mutex_unlock(&stats_mutex);
        
        // Parse packet
        MotorStatusPacket status;
        uint8_t src_mac[6];
        
        if (parse_motor_status(buffer, len, &status, src_mac) < 0) {
            // Check if it's our own TX
            wifi_header_t* wifi_hdr = (wifi_header_t*)buffer;
            if (mac_equals(wifi_hdr->addr2, computer_mac)) {
                pthread_mutex_lock(&stats_mutex);
                stats.packets_own_tx++;
                pthread_mutex_unlock(&stats_mutex);
            } else {
                pthread_mutex_lock(&stats_mutex);
                stats.packets_other++;
                pthread_mutex_unlock(&stats_mutex);
            }
            continue;
        }
        
        // Update motor state
        if (mac_equals(src_mac, esp32_motor1_mac)) {
            pthread_mutex_lock(&stats_mutex);
            stats.packets_from_motor1++;
            
            // Check for sequence gaps
            if (stats.packets_from_motor1 > 1) {
                uint16_t expected = (stats.last_seq_motor1 + 1) & 0xFFFF;
                if (status.sequence != expected) {
                    stats.seq_gaps_motor1++;
                    uint16_t gap = (status.sequence - expected) & 0xFFFF;
                    if (gap < 1000) {  // Reasonable gap
                        stats.lost_packets_motor1 += gap;
                    }
                }
            }
            stats.last_seq_motor1 = status.sequence;
            pthread_mutex_unlock(&stats_mutex);
            
            if (test_mode == MODE_BASIC_PID) {
                pthread_mutex_lock(&motor1_mutex);
                motor1_state.position = status.position;
                motor1_state.velocity = status.velocity;
                motor1_state.torque_feedback = status.torque;
                motor1_state.last_update_us = get_timestamp_us();
                motor1_state.valid = 1;
                pthread_mutex_unlock(&motor1_mutex);
            }
            
        } else if (mac_equals(src_mac, esp32_motor2_mac)) {
            pthread_mutex_lock(&stats_mutex);
            stats.packets_from_motor2++;
            
            // Check for sequence gaps
            if (stats.packets_from_motor2 > 1) {
                uint16_t expected = (stats.last_seq_motor2 + 1) & 0xFFFF;
                if (status.sequence != expected) {
                    stats.seq_gaps_motor2++;
                    uint16_t gap = (status.sequence - expected) & 0xFFFF;
                    if (gap < 1000) {  // Reasonable gap
                        stats.lost_packets_motor2 += gap;
                    }
                }
            }
            stats.last_seq_motor2 = status.sequence;
            pthread_mutex_unlock(&stats_mutex);
            
            if (test_mode == MODE_BASIC_PID) {
                pthread_mutex_lock(&motor2_mutex);
                motor2_state.position = status.position;
                motor2_state.velocity = status.velocity;
                motor2_state.torque_feedback = status.torque;
                motor2_state.last_update_us = get_timestamp_us();
                motor2_state.valid = 1;
                pthread_mutex_unlock(&motor2_mutex);
            }
        }
    }
    
    printf("RX thread exiting\n");
    return NULL;
}

// TX thread (for TX_ONLY and BASIC_PID modes)
void* tx_thread(void* arg) {
    printf("TX thread started\n");
    
    uint16_t seq_motor1 = 0;
    uint16_t seq_motor2 = 0;
    
    while (running) {
        if (test_mode == MODE_TX_ONLY) {
            // Just send dummy commands at 200Hz
            send_motor_command(1, 0.0f, seq_motor1++);
            send_motor_command(2, 0.0f, seq_motor2++);
            usleep(5000);  // 5ms = 200Hz
            
        } else if (test_mode == MODE_BASIC_PID) {
            // Get motor states
            pthread_mutex_lock(&motor1_mutex);
            float pos1 = motor1_state.position;
            float vel1 = motor1_state.velocity;
            int valid1 = motor1_state.valid;
            pthread_mutex_unlock(&motor1_mutex);
            
            pthread_mutex_lock(&motor2_mutex);
            float pos2 = motor2_state.position;
            float vel2 = motor2_state.velocity;
            int valid2 = motor2_state.valid;
            pthread_mutex_unlock(&motor2_mutex);
            
            // Calculate impedance control (bilateral teleoperation)
            if (valid1 && valid2) {
                float torque1 = calculate_impedance_control(pos2, vel2, pos1, vel1);
                float torque2 = calculate_impedance_control(pos1, vel1, pos2, vel2);
                
                send_motor_command(1, torque1, seq_motor1++);
                send_motor_command(2, torque2, seq_motor2++);
            } else {
                // Send zero torque if not initialized
                send_motor_command(1, 0.0f, seq_motor1++);
                send_motor_command(2, 0.0f, seq_motor2++);
            }
            
            usleep(5000);  // 5ms = 200Hz
        }
    }
    
    printf("TX thread exiting\n");
    return NULL;
}

// Print statistics
void print_statistics() {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    double elapsed = (now.tv_sec - start_time.tv_sec) + (now.tv_nsec - start_time.tv_nsec) / 1e9;
    
    pthread_mutex_lock(&stats_mutex);
    
    printf("\n");
    printf("=================================================================\n");
    printf("                    COLLISION TEST STATISTICS                    \n");
    printf("=================================================================\n");
    printf("Test Mode:        %s\n", 
           test_mode == MODE_TX_ONLY ? "TX ONLY" :
           test_mode == MODE_RX_ONLY ? "RX ONLY" : "BASIC PID");
    printf("Duration:         %.2f seconds\n", elapsed);
    printf("Interface:        %s\n", interface_name);
    printf("\n");
    
    if (test_mode != MODE_RX_ONLY) {
        printf("--- TX STATISTICS ---\n");
        printf("Packets sent:     %lu (%.1f pkt/s)\n", 
               stats.packets_sent, stats.packets_sent / elapsed);
        printf("\n");
    }
    
    if (test_mode != MODE_TX_ONLY) {
        printf("--- RX STATISTICS ---\n");
        printf("Total received:   %lu (%.1f pkt/s)\n", 
               stats.packets_received, stats.packets_received / elapsed);
        printf("From Motor 1:     %lu (%.1f pkt/s)\n", 
               stats.packets_from_motor1, stats.packets_from_motor1 / elapsed);
        printf("From Motor 2:     %lu (%.1f pkt/s)\n", 
               stats.packets_from_motor2, stats.packets_from_motor2 / elapsed);
        printf("Own TX:           %lu (%.1f pkt/s)\n", 
               stats.packets_own_tx, stats.packets_own_tx / elapsed);
        printf("Other:            %lu\n", stats.packets_other);
        printf("Parse failures:   %lu\n", stats.parse_failures);
        printf("Checksum errors:  %lu\n", stats.checksum_failures);
        printf("\n");
        
        printf("--- PACKET LOSS (Sequence-based) ---\n");
        uint64_t total_expected_motor1 = stats.packets_from_motor1 + stats.lost_packets_motor1;
        uint64_t total_expected_motor2 = stats.packets_from_motor2 + stats.lost_packets_motor2;
        
        printf("Motor 1:\n");
        printf("  Received:       %lu\n", stats.packets_from_motor1);
        printf("  Lost:           %lu\n", stats.lost_packets_motor1);
        printf("  Seq gaps:       %lu\n", stats.seq_gaps_motor1);
        printf("  Loss rate:      %.2f%%\n", 
               total_expected_motor1 > 0 ? 
               (100.0 * stats.lost_packets_motor1 / total_expected_motor1) : 0.0);
        
        printf("Motor 2:\n");
        printf("  Received:       %lu\n", stats.packets_from_motor2);
        printf("  Lost:           %lu\n", stats.lost_packets_motor2);
        printf("  Seq gaps:       %lu\n", stats.seq_gaps_motor2);
        printf("  Loss rate:      %.2f%%\n", 
               total_expected_motor2 > 0 ? 
               (100.0 * stats.lost_packets_motor2 / total_expected_motor2) : 0.0);
        
        uint64_t total_lost = stats.lost_packets_motor1 + stats.lost_packets_motor2;
        uint64_t total_expected = total_expected_motor1 + total_expected_motor2;
        printf("\nCombined Loss:    %.2f%% (%lu/%lu)\n", 
               total_expected > 0 ? (100.0 * total_lost / total_expected) : 0.0,
               total_lost, total_expected);
    }
    
    if (test_mode != MODE_TX_ONLY && test_mode != MODE_RX_ONLY) {
        printf("\n--- OWN TX MULTIPLIER ---\n");
        printf("Own TX / Sent:    %.2fx\n", 
               stats.packets_sent > 0 ? 
               ((double)stats.packets_own_tx / stats.packets_sent) : 0.0);
    }
    
    printf("=================================================================\n");
    
    pthread_mutex_unlock(&stats_mutex);
}

int main(int argc, char* argv[]) {
    if (argc != 4) {
        printf("Usage: %s <mode> <interface> <duration_seconds>\n", argv[0]);
        printf("  mode: tx_only, rx_only, or pid\n");
        printf("  Example: sudo %s pid wlp2s0 30\n", argv[0]);
        return 1;
    }
    
    // Parse mode
    if (strcmp(argv[1], "tx_only") == 0) {
        test_mode = MODE_TX_ONLY;
        printf("Mode: TX ONLY (no RX thread)\n");
    } else if (strcmp(argv[1], "rx_only") == 0) {
        test_mode = MODE_RX_ONLY;
        printf("Mode: RX ONLY (no TX)\n");
    } else if (strcmp(argv[1], "pid") == 0) {
        test_mode = MODE_BASIC_PID;
        printf("Mode: BASIC PID (bilateral teleoperation)\n");
    } else {
        printf("Error: Invalid mode '%s'\n", argv[1]);
        return 1;
    }
    
    strncpy(interface_name, argv[2], IFNAMSIZ - 1);
    test_duration = atoi(argv[3]);
    
    printf("Interface: %s\n", interface_name);
    printf("Duration: %d seconds\n", test_duration);
    printf("\n");
    
    // Setup signal handler
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Setup socket
    sockfd = setup_raw_socket(interface_name);
    if (sockfd < 0) {
        printf("Failed to setup raw socket\n");
        return 1;
    }
    
    printf("Raw socket created successfully\n");
    printf("\n");
    
    // Print control parameters for PID mode
    if (test_mode == MODE_BASIC_PID) {
        printf("Impedance Control Parameters (Ben Katz):\n");
        printf("  K (spring):     %.3f Nm/rad\n", K_SPRING);
        printf("  B (damping):    %.3f Nm*s/rad\n", B_DAMPING);
        printf("  Torque limit:   ±5.0 Nm\n");
        printf("  Control rate:   200 Hz\n");
        printf("\n");
    }
    
    clock_gettime(CLOCK_MONOTONIC, &start_time);
    
    // Start threads based on mode
    pthread_t rx_tid = 0, tx_tid = 0;
    
    if (test_mode != MODE_TX_ONLY) {
        if (pthread_create(&rx_tid, NULL, rx_thread, NULL) != 0) {
            perror("pthread_create rx");
            close(sockfd);
            return 1;
        }
    }
    
    if (test_mode != MODE_RX_ONLY) {
        if (pthread_create(&tx_tid, NULL, tx_thread, NULL) != 0) {
            perror("pthread_create tx");
            running = 0;
            if (rx_tid) pthread_join(rx_tid, NULL);
            close(sockfd);
            return 1;
        }
    }
    
    printf("Test running... Press Ctrl+C to stop early\n");
    printf("\n");
    
    // Print progress
    for (int i = 0; i < test_duration && running; i++) {
        sleep(1);
        if (running) {
            printf("  %d/%d seconds...\r", i + 1, test_duration);
            fflush(stdout);
        }
    }
    
    printf("\nStopping test...\n");
    running = 0;
    
    // Wait for threads to finish
    if (rx_tid) pthread_join(rx_tid, NULL);
    if (tx_tid) pthread_join(tx_tid, NULL);
    
    // Print final statistics
    print_statistics();
    
    close(sockfd);
    printf("\nTest complete!\n");
    
    return 0;
}
