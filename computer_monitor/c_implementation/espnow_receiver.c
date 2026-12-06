/*
 * Fast C-based ESP-NOW Receiver for Bilateral Teleoperation
 * Based on: https://github.com/thomasfla/Linux-ESPNOW
 * 
 * This is a high-performance alternative to Python/Scapy for receiving
 * ESP-NOW packets from ESP32 motors at high rates (500Hz per motor).
 *
 * Compile: gcc -o espnow_receiver espnow_receiver.c -O3 -Wall
 * Run: sudo ./espnow_receiver wlp1s0
 * 
 * Make sure WiFi interface is in monitor mode on channel 1:
 *   sudo ifconfig wlp1s0 down
 *   sudo iwconfig wlp1s0 mode monitor  
 *   sudo ifconfig wlp1s0 up
 *   sudo iwconfig wlp1s0 channel 1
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
#include <math.h>  // For fabs()

// Network headers - order matters!
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>

// Packet and buffer sizes
#define MAX_PACKET_LEN 1000
#define MOTOR_STATE_SIZE 24  // Size of MotorState struct from ESP32

// Math constants
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// BPF filter to capture only ESP-NOW packets
// Equivalent to: type 0 subtype 0xd0 and wlan[24:4]=0x7f18fe34 and wlan[32]=221
#define FILTER_LENGTH 20

static struct sock_filter bpfcode[FILTER_LENGTH] = {
    { 0x30, 0, 0, 0x00000003 },  // ldb [3]        // radiotap header length : MS byte
    { 0x64, 0, 0, 0x00000008 },  // lsh #8         // left shift it
    { 0x7,  0, 0, 0x00000000 },  // tax            // 'store' it in X register
    { 0x30, 0, 0, 0x00000002 },  // ldb [2]        // radiotap header length : LS byte
    { 0x4c, 0, 0, 0x00000000 },  // or  x          // combine A & X to get radiotap header length in A
    { 0x7,  0, 0, 0x00000000 },  // tax            // 'store' it in X
    { 0x50, 0, 0, 0x00000000 },  // ldb [x + 0]    // right after radiotap header is the type and subtype
    { 0x54, 0, 0, 0x000000fc },  // and #0xfc      // mask the interesting bits, a.k.a 0b1111 1100
    { 0x15, 0, 10, 0x000000d0 }, // jeq #0xd0 jt 9 jf 19    // compare the types (0) and subtypes (0xd)
    { 0x40, 0, 0, 0x00000018 },  // Ld  [x + 24]   // 24 bytes after radiotap header is category and OUI
    { 0x15, 0, 8, 0x7f18fe34 },  // jeq #0x7f18fe34 jt 11 jf 19 // Compare with category = 127 and OUI 18:fe:34
    { 0x50, 0, 0, 0x00000020 },  // ldb [x + 32]   // element id
    { 0x15, 0, 6, 0x000000dd },  // jeq #0xdd jt 13 jf 19   // element id should be 221
    { 0x40, 0, 0, 0x00000021 },  // Ld  [x + 33]   // OUI (again!) on 3 LS bytes
    { 0x54, 0, 0, 0x00ffffff },  // and #0xffffff  // Mask the 3 LS bytes
    { 0x15, 0, 3, 0x0018fe34 },  // jeq #0x18fe34 jt 16 jf 19 // Compare with OUI 18:fe:34
    { 0x50, 0, 0, 0x00000025 },  // ldb [x + 37]   // Type
    { 0x15, 0, 1, 0x00000004 },  // jeq #0x4 jt 18 jf 19    // Compare type with 0x4 (ESP_NOW)
    { 0x6,  0, 0, 0x00040000 },  // ret #262144    // return 'True'
    { 0x6,  0, 0, 0x00000000 },  // ret #0         // return 'False'
};

// MotorState structure (MUST match ESP32 definition EXACTLY with padding!)
// ESP32 C++ compiler adds alignment padding even with __attribute__((packed))
typedef struct __attribute__((packed)) {
    uint8_t motor_id;      // Offset 0 (1 byte)
    uint8_t _pad1;         // Offset 1 (compiler alignment padding)
    uint16_t seq_num;      // Offset 2 (2 bytes)
    uint8_t padding;       // Offset 4 (1 byte - explicit padding field)
    uint8_t _pad2[3];      // Offset 5-7 (compiler alignment padding)
    uint32_t timestamp_us; // Offset 8 (4 bytes)
    float position;        // Offset 12 (4 bytes)
    float velocity;        // Offset 16 (4 bytes)
    float torque;          // Offset 20 (4 bytes)
} MotorState;  // Total: 24 bytes (verified against Python struct '<BxHxxxxIfff')

// Statistics
static uint64_t total_packets = 0;
static uint64_t motor1_packets = 0;
static uint64_t motor2_packets = 0;
static uint64_t parse_errors = 0;
static struct timespec start_time;
static volatile int running = 1;

// Track packets from specific ESP32: A8:42:E3:CA:2D:E4
static uint8_t TARGET_ESP32_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};
static uint64_t target_esp32_packets = 0;

// Sequence tracking for packet loss calculation
typedef struct {
    uint16_t first_seq;       // First sequence number WE SAW (not from ESP32 boot!)
    uint16_t last_seq;        // Last sequence number we saw
    uint64_t received_count;  // How many packets we actually received
    uint64_t expected_count;  // Based on seq difference (last - first + 1)
    int initialized;
} SequenceTracker;

static SequenceTracker seq_tracker[10];  // One per MAC address

// Broadcast MAC address (FF:FF:FF:FF:FF:FF)
static uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// Track unique source MACs (optional - for statistics)
typedef struct {
    uint8_t mac[6];
    uint64_t count;
} MacStats;

static MacStats mac_table[10];  // Track up to 10 different source MACs
static int mac_count = 0;

// Signal handler for clean exit
void signal_handler(int sig) {
    (void)sig;  // Suppress unused parameter warning
    running = 0;
}

// Get current time in seconds
double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// Print packet in hex (for debugging)
void print_packet_hex(uint8_t *data, int len) {
    printf("----------------------------new packet-----------------------------------\n");
    for (int i = 0; i < len; i++) {
        if (i % 16 == 0)
            printf("\n%04x: ", i);
        printf("%02x ", data[i]);
    }
    printf("\n\n");
}

// Print raw ESP-NOW payload in hex for debugging
void print_raw_espnow_payload(uint8_t *packet, int len, int data_offset, int payload_size) {
    printf("=== RAW ESP-NOW PAYLOAD (%d bytes) ===\n", payload_size);
    for (int i = 0; i < payload_size && (data_offset + i) < len; i++) {
        printf("%02X ", packet[data_offset + i]);
        if ((i + 1) % 8 == 0) printf("\n");
    }
    printf("\n");
}

// Print motor state with field-by-field breakdown
void print_motor_state_detailed(MotorState *state, uint8_t *src_mac, uint64_t packet_num) {
    printf("\n╔══════════════════════════════════════════════════════════════╗\n");
    printf("║ Packet #%-5lu from %02X:%02X:%02X:%02X:%02X:%02X             ║\n",
           packet_num,
           src_mac[0], src_mac[1], src_mac[2],
           src_mac[3], src_mac[4], src_mac[5]);
    printf("╠══════════════════════════════════════════════════════════════╣\n");
    printf("║ Motor ID:     %-3u                                          ║\n", state->motor_id);
    printf("║ Sequence:     %-5u                                        ║\n", state->seq_num);
    printf("║ Timestamp:    %-10u us (%.3f s)                   ║\n", 
           state->timestamp_us, state->timestamp_us / 1e6);
    printf("║ Position:     %+8.4f rad (%+7.2f°)                    ║\n", 
           state->position, state->position * 180.0 / M_PI);
    printf("║ Velocity:     %+8.4f rad/s                             ║\n", state->velocity);
    printf("║ Torque:       %+8.4f N⋅m                               ║\n", state->torque);
    printf("╚══════════════════════════════════════════════════════════════╝\n\n");
}

// Extract MAC address from packet
void extract_mac(uint8_t *packet, int radiotap_len, uint8_t *mac) {
    // Source MAC is at offset 10 after radiotap header (in 802.11 header)
    memcpy(mac, packet + radiotap_len + 10, 6);
}

// Update MAC statistics table
void update_mac_stats(uint8_t *mac) {
    // Check if this is the target ESP32
    if (memcmp(mac, TARGET_ESP32_MAC, 6) == 0) {
        target_esp32_packets++;
    }
    
    // Check if this MAC is already in the table
    for (int i = 0; i < mac_count; i++) {
        if (memcmp(mac_table[i].mac, mac, 6) == 0) {
            mac_table[i].count++;
            return;
        }
    }
    
    // Add new MAC if we have space
    if (mac_count < 10) {
        memcpy(mac_table[mac_count].mac, mac, 6);
        mac_table[mac_count].count = 1;
        mac_count++;
    }
}

// Update sequence tracking and calculate packet loss
void update_sequence_stats(uint8_t *mac, uint16_t seq_num) {
    // Find or create tracker for this MAC
    int tracker_idx = -1;
    for (int i = 0; i < mac_count; i++) {
        if (memcmp(mac_table[i].mac, mac, 6) == 0) {
            tracker_idx = i;
            break;
        }
    }
    
    if (tracker_idx < 0) return;  // MAC not found (shouldn't happen)
    
    SequenceTracker *tracker = &seq_tracker[tracker_idx];
    tracker->received_count++;
    
    if (!tracker->initialized) {
        // FIRST packet we see - this is our baseline!
        tracker->first_seq = seq_num;
        tracker->last_seq = seq_num;
        tracker->expected_count = 1;  // We've seen 1 packet so far
        tracker->initialized = 1;
    } else {
        // Update last sequence number
        tracker->last_seq = seq_num;
        
        // Calculate expected count: (last - first + 1) accounting for wraparound
        // CRITICAL FIX: ESP32 increments the HIGH BYTE (byte 3), NOT the low byte!
        // When read as little-endian uint16_t, we need to extract HIGH byte (>> 8)
        uint8_t first_seq_high = (tracker->first_seq >> 8) & 0xFF;
        uint8_t last_seq_high = (tracker->last_seq >> 8) & 0xFF;
        
        uint16_t seq_span;
        if (last_seq_high >= first_seq_high) {
            seq_span = last_seq_high - first_seq_high + 1;
        } else {
            // Handle 8-bit wraparound (255 -> 0)
            seq_span = (256 - first_seq_high) + last_seq_high + 1;
        }
        
        tracker->expected_count = seq_span;
    }
}

// Parse ESP-NOW data payload
int parse_espnow_data(uint8_t *packet, int len, MotorState *state, uint8_t *src_mac) {
    // Calculate radiotap header length (first 2 bytes in little endian)
    int radiotap_len = packet[2] | (packet[3] << 8);
    
    if (radiotap_len < 0 || radiotap_len > len - 50) {
        return -1;  // Invalid radiotap length
    }
    
    // Extract source MAC
    extract_mac(packet, radiotap_len, src_mac);
    
    // ESP-NOW data starts at: radiotap + 24 (MAC header) + 4 (category/OUI) + 
    //                         1 (element ID) + 1 (length) + 3 (OUI) + 1 (type) + 4 (version/random)
    int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;
    
    if (data_offset + (int)sizeof(MotorState) > len) {
        return -2;  // Not enough data
    }
    
    // Copy motor state data (now correctly aligned!)
    memcpy(state, packet + data_offset, sizeof(MotorState));
    
    // Return positive value (data_offset) on success for hex dumping
    return data_offset;
}

// Create raw socket with BPF filter
int create_raw_socket(char *dev, struct sock_fprog *bpf) {
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi, rb, attach_filter;

    bzero(&sll, sizeof(sll));
    bzero(&ifr, sizeof(ifr));

    // Create raw socket
    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd == -1) {
        perror("Failed to create socket");
        return -1;
    }

    // Get interface index
    strncpy((char *)ifr.ifr_name, dev, IFNAMSIZ);
    ifi = ioctl(fd, SIOCGIFINDEX, &ifr);
    if (ifi == -1) {
        perror("Failed to get interface index");
        close(fd);
        return -1;
    }

    // Bind socket to interface
    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_family = PF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_pkttype = PACKET_OTHERHOST;

    rb = bind(fd, (struct sockaddr *)&sll, sizeof(sll));
    if (rb == -1) {
        perror("Failed to bind socket");
        close(fd);
        return -1;
    }

    // Attach BPF filter
    attach_filter = setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf));
    if (attach_filter == -1) {
        perror("Failed to attach BPF filter");
        close(fd);
        return -1;
    }

    return fd;
}

// Print statistics with packet loss analysis
void print_statistics() {
    double elapsed = get_time_seconds();
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    elapsed = (now.tv_sec - start_time.tv_sec) + (now.tv_nsec - start_time.tv_nsec) / 1e9;
    
    printf("\n╔════════════════════════════════════════════════════════════════╗\n");
    printf("║                    FINAL STATISTICS                            ║\n");
    printf("╠════════════════════════════════════════════════════════════════╣\n");
    printf("║ Duration:        %.1f seconds                                 ║\n", elapsed);
    printf("║ Total received:  %lu packets (%.1f pkt/s)                    ║\n", 
           total_packets, total_packets / elapsed);
    printf("║ Parse errors:    %lu                                          ║\n", parse_errors);
    printf("╚════════════════════════════════════════════════════════════════╝\n\n");
    
    printf("╔════════════════════════════════════════════════════════════════╗\n");
    printf("║              PACKET LOSS ANALYSIS (by MAC)                    ║\n");
    printf("╠════════════════════════════════════════════════════════════════╣\n");
    
    for (int i = 0; i < mac_count; i++) {
        SequenceTracker *tracker = &seq_tracker[i];
        
        printf("║ MAC: %02X:%02X:%02X:%02X:%02X:%02X                             ║\n",
               mac_table[i].mac[0], mac_table[i].mac[1], mac_table[i].mac[2],
               mac_table[i].mac[3], mac_table[i].mac[4], mac_table[i].mac[5]);
        
        if (tracker->initialized && tracker->expected_count > 0) {
            // CORRECT FORMULA: Expected = (last_seq - first_seq + 1)
            // This is the number of packets ESP32 SHOULD have sent in this range
            uint64_t expected_in_range = tracker->expected_count;
            uint64_t lost = expected_in_range - tracker->received_count;
            double loss_percent = 100.0 * lost / expected_in_range;
            
            printf("║   First seq:     %u (first packet WE captured)            ║\n",
                   tracker->first_seq);
            printf("║   Last seq:      %u (last packet WE captured)             ║\n",
                   tracker->last_seq);
            printf("║   Expected:      %lu packets (last - first + 1)           ║\n",
                   expected_in_range);
            printf("║   Received:      %lu packets (%.1f pkt/s)                  ║\n",
                   tracker->received_count, tracker->received_count / elapsed);
            printf("║   Lost:          %lu packets (%.1f%%)                      ║\n",
                   lost, loss_percent);
            printf("║                                                                ║\n");
            
            if (loss_percent < 5.0) {
                printf("║   Status:        ✅ EXCELLENT (< 5%% loss)                  ║\n");
            } else if (loss_percent < 20.0) {
                printf("║   Status:        ✅ GOOD (< 20%% loss)                      ║\n");
            } else if (loss_percent < 50.0) {
                printf("║   Status:        ⚠️  MARGINAL (20-50%% loss)                ║\n");
            } else {
                printf("║   Status:        ❌ POOR (> 50%% loss)                      ║\n");
            }
            
            printf("║                                                                ║\n");
            printf("║   📝 Note: Loss calculated from FIRST to LAST packet          ║\n");
            printf("║      we captured (not from ESP32 boot time!)                  ║\n");
            printf("║                                                                ║\n");
        } else {
            printf("║   Received:      %lu packets (%.1f pkt/s)                  ║\n",
                   mac_table[i].count, mac_table[i].count / elapsed);
            printf("║   (No sequence analysis available)                         ║\n");
            printf("║                                                                ║\n");
        }
    }
    printf("╚════════════════════════════════════════════════════════════════╝\n");
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: sudo %s <interface>\n", argv[0]);
        fprintf(stderr, "Example: sudo %s wlp1s0\n", argv[0]);
        fprintf(stderr, "\nMake sure interface is in monitor mode on channel 1:\n");
        fprintf(stderr, "  sudo ifconfig wlp1s0 down\n");
        fprintf(stderr, "  sudo iwconfig wlp1s0 mode monitor\n");
        fprintf(stderr, "  sudo ifconfig wlp1s0 up\n");
        fprintf(stderr, "  sudo iwconfig wlp1s0 channel 1\n");
        return 1;
    }

    char *dev = argv[1];
    uint8_t buff[MAX_PACKET_LEN];
    struct sock_fprog bpf = {FILTER_LENGTH, bpfcode};
    
    // Set up signal handler
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Start timing
    clock_gettime(CLOCK_MONOTONIC, &start_time);
    
    printf("========================================\n");
    printf("ESP-NOW Receiver (C implementation)\n");
    printf("========================================\n");
    printf("Interface: %s\n", dev);
    printf("MotorState size: %lu bytes\n", sizeof(MotorState));
    printf("Mode: BROADCAST (accepts packets from ALL ESP32s)\n");
    printf("\n");
    printf("⚠️  WARNING: This will capture packets from ALL ESP32\n");
    printf("   devices in range! Use MAC filtering if needed.\n");
    printf("\n");

    // Create raw socket
    int sock_fd = create_raw_socket(dev, &bpf);
    if (sock_fd == -1) {
        return 1;
    }

    printf("✓ Raw socket created\n");
    printf("✓ BPF filter attached\n");
    printf("\nWaiting for ESP-NOW packets... (Ctrl+C to stop)\n\n");

    // Variables for rate display
    double last_print = get_time_seconds();
    uint64_t last_total = 0;

    // Main receive loop
    while (running) {
        int len = recvfrom(sock_fd, buff, MAX_PACKET_LEN, 0, NULL, 0);

        if (len < 0) {
            if (running) {
                perror("Socket receive failed");
            }
            break;
        }

        total_packets++;
        
        // Parse packet
        MotorState state;
        uint8_t src_mac[6];
        
        int result = parse_espnow_data(buff, len, &state, src_mac);
        
        if (result > 0) {  // Positive result = data_offset (success)
            // Successfully parsed - track source MAC
            update_mac_stats(src_mac);
            update_sequence_stats(src_mac, state.seq_num);
            
            // Print first 5 packets in FULL DETAIL (hex + decoded)
            if (total_packets <= 5) {
                printf("\n========== DIAGNOSTIC PACKET #%lu ==========\n", total_packets);
                print_raw_espnow_payload(buff, len, result, sizeof(MotorState));
                print_motor_state_detailed(&state, src_mac, total_packets);
            }
            // Print packets 6-20 with less detail BUT INCLUDE MAC for identification
            else if (total_packets <= 30) {
                printf("Packet #%lu: MAC %02X:%02X:***:%02X | Motor %3u, Seq %5u | Pos %8.3f, Vel %8.3f\n",
                       total_packets,
                       src_mac[0], src_mac[1], src_mac[5],  // Show partial MAC
                       state.motor_id, state.seq_num,
                       state.position, state.velocity);
                
                // Warn about suspicious data
                if (state.motor_id > 10) {
                    printf("         ⚠️  WARNING: Motor ID %u suspicious - likely different ESP32 device!\n", state.motor_id);
                }
                if (fabs(state.position) > 10.0) {
                    printf("         ⚠️  WARNING: Position %.1f rad suspicious - wrong packet format?\n", state.position);
                }
            }
        } else {
            parse_errors++;
            
            // Print first few parse errors for debugging
            if (parse_errors <= 3) {
                printf("❌ Parse error #%lu (code: %d, len: %d)\n", parse_errors, result, len);
            }
        }
        
        // Print rate every second
        double now = get_time_seconds();
        if (now - last_print >= 1.0) {
            uint64_t pkt_this_sec = total_packets - last_total;
            printf("[%.0fs] Received: %lu packets (%.1f pkt/s this second, %.1f avg) | ESP32 A8:42:E3:CA:2D:E4: %lu packets\n",
                   now - (start_time.tv_sec + start_time.tv_nsec / 1e9),
                   total_packets,
                   pkt_this_sec / (now - last_print),
                   total_packets / (now - (start_time.tv_sec + start_time.tv_nsec / 1e9)),
                   target_esp32_packets);
            last_print = now;
            last_total = total_packets;
        }
    }

    printf("\n\nShutting down...\n");
    close(sock_fd);
    
    print_statistics();
    
    printf("\nDone.\n");
    return 0;
}
