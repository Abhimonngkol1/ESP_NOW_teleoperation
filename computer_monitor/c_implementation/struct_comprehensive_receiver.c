/*
 * ESP-NOW Comprehensive Struct Debug Receiver
 * 
 * This receiver captures and analyzes 10 unique test packets sent by the
 * comprehensive struct debug firmware, allowing us to fully map the struct
 * layout and verify all field offsets, endianness, and encoding.
 *
 * Compile: gcc -o struct_comprehensive_receiver struct_comprehensive_receiver.c -O3 -Wall
 * Run: sudo ./struct_comprehensive_receiver wlp1s0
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
#include <unistd.h>
#include <signal.h>
#include <math.h>

// Network headers
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>
#include <linux/sockios.h>

#define MAX_PACKET_LEN 1000
#define NUM_TEST_PACKETS 10
#define MOTOR_STATE_SIZE 25

// BPF filter for ESP-NOW packets
#define FILTER_LENGTH 20

static struct sock_filter bpfcode[FILTER_LENGTH] = {
    { 0x30, 0, 0, 0x00000003 },
    { 0x64, 0, 0, 0x00000008 },
    { 0x7,  0, 0, 0x00000000 },
    { 0x30, 0, 0, 0x00000002 },
    { 0x4c, 0, 0, 0x00000000 },
    { 0x7,  0, 0, 0x00000000 },
    { 0x50, 0, 0, 0x00000000 },
    { 0x54, 0, 0, 0x000000fc },
    { 0x15, 0, 10, 0x000000d0 },
    { 0x40, 0, 0, 0x00000018 },
    { 0x15, 0, 8, 0x7f18fe34 },
    { 0x50, 0, 0, 0x00000020 },
    { 0x15, 0, 6, 0x000000dd },
    { 0x40, 0, 0, 0x00000021 },
    { 0x54, 0, 0, 0x00ffffff },
    { 0x15, 0, 3, 0x0018fe34 },
    { 0x50, 0, 0, 0x00000025 },
    { 0x15, 0, 1, 0x00000004 },
    { 0x6,  0, 0, 0x00040000 },
    { 0x6,  0, 0, 0x00000000 },
};

static volatile int running = 1;

// Expected test packet values
typedef struct {
    uint8_t motor_id;
    uint16_t seq_num;
    uint8_t padding;
    uint32_t timestamp_us;
    float position;
    float velocity;
    float torque;
} ExpectedPacket;

ExpectedPacket expected_packets[NUM_TEST_PACKETS] = {
    {0x00, 0x1000, 0x00, 1000000, 0.0f, 0.0f, 0.0f},
    {0x11, 0x1111, 0x11, 1111111, 1.1f, 11.1f, 111.1f},
    {0x22, 0x2222, 0x22, 2222222, 2.2f, 22.2f, 222.2f},
    {0x33, 0x3333, 0x33, 3333333, 3.3f, 33.3f, 333.3f},
    {0x44, 0x4444, 0x44, 4444444, 4.4f, 44.4f, 444.4f},
    {0x55, 0x5555, 0x55, 5555555, 5.5f, 55.5f, 555.5f},
    {0x66, 0x6666, 0x66, 6666666, 6.6f, 66.6f, 666.6f},
    {0x77, 0x7777, 0x77, 7777777, 7.7f, 77.7f, 777.7f},
    {0x88, 0x8888, 0x88, 8888888, 8.8f, 88.8f, 888.8f},
    {0x99, 0x9999, 0x99, 9999999, 9.9f, 99.9f, 999.9f}
};

// Captured packets
typedef struct {
    uint8_t data[MOTOR_STATE_SIZE];
    int captured;
} CapturedPacket;

CapturedPacket captured_packets[NUM_TEST_PACKETS];
int packets_captured = 0;

void signal_handler(int sig) {
    (void)sig;
    running = 0;
}

// Identify which test packet this is based on motor_id pattern
int identify_packet(uint8_t *payload) {
    // Check all possible motor_id byte positions (0-4)
    for (int offset = 0; offset < 5 && offset < MOTOR_STATE_SIZE; offset++) {
        uint8_t val = payload[offset];
        // Check if it matches any expected motor_id
        for (int i = 0; i < NUM_TEST_PACKETS; i++) {
            if (val == expected_packets[i].motor_id) {
                return i;
            }
        }
    }
    return -1;  // Unknown
}

void print_packet_comparison(int packet_idx, uint8_t *payload) {
    printf("\n╔════════════════════════════════════════════════════════════════════╗\n");
    printf("║                     PACKET #%d ANALYSIS                             ║\n", packet_idx);
    printf("╚════════════════════════════════════════════════════════════════════╝\n\n");
    
    ExpectedPacket *expected = &expected_packets[packet_idx];
    
    printf("Expected Values:\n");
    printf("  motor_id:     0x%02X (%u)\n", expected->motor_id, expected->motor_id);
    printf("  seq_num:      0x%04X (%u)\n", expected->seq_num, expected->seq_num);
    printf("  padding:      0x%02X (%u)\n", expected->padding, expected->padding);
    printf("  timestamp_us: 0x%08X (%u)\n", expected->timestamp_us, expected->timestamp_us);
    printf("  position:     %.2f\n", expected->position);
    printf("  velocity:     %.2f\n", expected->velocity);
    printf("  torque:       %.2f\n\n", expected->torque);
    
    printf("Raw Bytes Received:\n");
    for (int i = 0; i < MOTOR_STATE_SIZE; i++) {
        printf("  [%2d] 0x%02X (%3u)", i, payload[i], payload[i]);
        
        // Try to match with expected values
        int matched = 0;
        
        // Check motor_id
        if (payload[i] == expected->motor_id) {
            printf("  ← motor_id");
            matched = 1;
        }
        
        // Check seq_num bytes (little endian: LSB first)
        uint16_t seq_le = expected->seq_num;
        uint8_t seq_lsb = seq_le & 0xFF;
        uint8_t seq_msb = (seq_le >> 8) & 0xFF;
        if (payload[i] == seq_lsb) {
            printf("  ← seq_num LSB");
            matched = 1;
        } else if (payload[i] == seq_msb) {
            printf("  ← seq_num MSB");
            matched = 1;
        }
        
        // Check padding
        if (!matched && payload[i] == expected->padding) {
            printf("  ← padding");
            matched = 1;
        }
        
        // Check timestamp bytes (little endian)
        uint32_t ts = expected->timestamp_us;
        for (int j = 0; j < 4; j++) {
            uint8_t ts_byte = (ts >> (j * 8)) & 0xFF;
            if (!matched && payload[i] == ts_byte) {
                printf("  ← timestamp byte %d", j);
                matched = 1;
                break;
            }
        }
        
        // Check float bytes
        if (!matched && i + 3 < MOTOR_STATE_SIZE) {
            uint32_t pos_bits, vel_bits, torque_bits;
            memcpy(&pos_bits, &expected->position, 4);
            memcpy(&vel_bits, &expected->velocity, 4);
            memcpy(&torque_bits, &expected->torque, 4);
            
            // Check each byte of each float
            for (int j = 0; j < 4; j++) {
                if (payload[i] == ((pos_bits >> (j * 8)) & 0xFF)) {
                    printf("  ← position byte %d", j);
                    matched = 1;
                    break;
                }
                if (payload[i] == ((vel_bits >> (j * 8)) & 0xFF)) {
                    printf("  ← velocity byte %d", j);
                    matched = 1;
                    break;
                }
                if (payload[i] == ((torque_bits >> (j * 8)) & 0xFF)) {
                    printf("  ← torque byte %d", j);
                    matched = 1;
                    break;
                }
            }
        }
        
        printf("\n");
    }
    printf("\n");
}

void analyze_all_packets() {
    printf("\n\n");
    printf("╔════════════════════════════════════════════════════════════════════╗\n");
    printf("║              COMPREHENSIVE STRUCT LAYOUT ANALYSIS                  ║\n");
    printf("╚════════════════════════════════════════════════════════════════════╝\n\n");
    
    printf("Captured %d/%d packets\n\n", packets_captured, NUM_TEST_PACKETS);
    
    if (packets_captured == 0) {
        printf("No packets captured!\n");
        return;
    }
    
    // Try to deduce field positions by looking at consistent patterns
    printf("Field Position Analysis:\n");
    printf("────────────────────────────────────────────────────────────────────\n\n");
    
    // Check each byte position across all captured packets
    for (int byte_pos = 0; byte_pos < MOTOR_STATE_SIZE; byte_pos++) {
        printf("Byte %2d: ", byte_pos);
        
        int all_match_motor_id = 1;
        int all_match_padding = 1;
        int all_match_seq_lsb = 1;
        int all_match_seq_msb = 1;
        int all_zero = 1;
        
        for (int i = 0; i < NUM_TEST_PACKETS; i++) {
            if (!captured_packets[i].captured) continue;
            
            uint8_t byte_val = captured_packets[i].data[byte_pos];
            
            if (byte_val != expected_packets[i].motor_id) all_match_motor_id = 0;
            if (byte_val != expected_packets[i].padding) all_match_padding = 0;
            if (byte_val != (expected_packets[i].seq_num & 0xFF)) all_match_seq_lsb = 0;
            if (byte_val != ((expected_packets[i].seq_num >> 8) & 0xFF)) all_match_seq_msb = 0;
            if (byte_val != 0) all_zero = 0;
        }
        
        if (all_match_motor_id) {
            printf("✓ motor_id (uint8_t)\n");
        } else if (all_match_seq_lsb) {
            printf("✓ seq_num LSB (byte 0 of uint16_t)\n");
        } else if (all_match_seq_msb) {
            printf("✓ seq_num MSB (byte 1 of uint16_t)\n");
        } else if (all_match_padding) {
            printf("✓ padding (uint8_t)\n");
        } else if (all_zero) {
            printf("  all zeros (might be part of float/uint32)\n");
        } else {
            printf("  varies (part of timestamp or float)\n");
        }
    }
    
    printf("\n");
    printf("────────────────────────────────────────────────────────────────────\n");
    printf("RECOMMENDED C STRUCT LAYOUT:\n");
    printf("────────────────────────────────────────────────────────────────────\n\n");
    printf("typedef struct __attribute__((packed)) {\n");
    
    // Determine layout based on captured data
    for (int i = 0; i < NUM_TEST_PACKETS; i++) {
        if (captured_packets[i].captured) {
            // Use first captured packet to deduce layout
            uint8_t *data = captured_packets[i].data;
            
            // Find motor_id
            for (int pos = 0; pos < MOTOR_STATE_SIZE; pos++) {
                if (data[pos] == expected_packets[i].motor_id) {
                    printf("    uint8_t motor_id;      // Offset %d\n", pos);
                    
                    // Seq num should be next (2 bytes)
                    printf("    uint16_t seq_num;      // Offset %d\n", pos + 1);
                    printf("    uint8_t padding;       // Offset %d\n", pos + 3);
                    printf("    uint32_t timestamp_us; // Offset %d\n", pos + 4);
                    printf("    float position;        // Offset %d\n", pos + 8);
                    printf("    float velocity;        // Offset %d\n", pos + 12);
                    printf("    float torque;          // Offset %d\n", pos + 16);
                    break;
                }
            }
            break;
        }
    }
    
    printf("} MotorState;  // Total: %d bytes\n\n", MOTOR_STATE_SIZE);
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: %s <interface>\n", argv[0]);
        printf("Example: sudo %s wlp1s0\n", argv[0]);
        return 1;
    }
    
    char *ifname = argv[1];
    
    // Initialize captured packets
    memset(captured_packets, 0, sizeof(captured_packets));
    
    printf("╔════════════════════════════════════════════════════════════════════╗\n");
    printf("║         ESP-NOW Comprehensive Struct Debug Receiver                ║\n");
    printf("╠════════════════════════════════════════════════════════════════════╣\n");
    printf("║  Interface: %-54s  ║\n", ifname);
    printf("║  Waiting for 10 unique test packets...                            ║\n");
    printf("║  Press Ctrl+C when done                                            ║\n");
    printf("╚════════════════════════════════════════════════════════════════════╝\n\n");
    
    // Set up signal handler
    signal(SIGINT, signal_handler);
    
    // Create raw socket
    int sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (sock < 0) {
        perror("socket");
        return 1;
    }
    
    // Bind to interface
    struct sockaddr_ll sll;
    memset(&sll, 0, sizeof(sll));
    sll.sll_family = AF_PACKET;
    sll.sll_ifindex = if_nametoindex(ifname);
    sll.sll_protocol = htons(ETH_P_ALL);
    
    if (bind(sock, (struct sockaddr *)&sll, sizeof(sll)) < 0) {
        perror("bind");
        close(sock);
        return 1;
    }
    
    // Apply BPF filter
    struct sock_fprog filter;
    filter.len = FILTER_LENGTH;
    filter.filter = bpfcode;
    
    if (setsockopt(sock, SOL_SOCKET, SO_ATTACH_FILTER, &filter, sizeof(filter)) < 0) {
        perror("setsockopt BPF filter");
        close(sock);
        return 1;
    }
    
    printf("✅ Socket created and filter applied\n");
    printf("✅ Listening for ESP-NOW packets...\n\n");
    
    uint8_t buffer[MAX_PACKET_LEN];
    int total_packets_received = 0;
    
    while (running && packets_captured < NUM_TEST_PACKETS) {
        int len = recv(sock, buffer, MAX_PACKET_LEN, 0);
        if (len < 0) {
            if (running) perror("recv");
            break;
        }
        
        total_packets_received++;
        
        // Get radiotap header length
        int radiotap_len = buffer[2] | (buffer[3] << 8);
        
        // ESP-NOW data starts at: radiotap + 24 (MAC header) + 4 (category/OUI) + 
        //                         1 (element ID) + 1 (length) + 3 (OUI) + 1 (type) + 4 (version/random)
        int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;
        
        // Calculate payload size
        int payload_size = len - data_offset;
        
        if (payload_size == MOTOR_STATE_SIZE) {
            uint8_t *payload = &buffer[data_offset];
            
            // Identify which packet this is
            int packet_idx = identify_packet(payload);
            
            if (packet_idx >= 0 && !captured_packets[packet_idx].captured) {
                // New packet captured!
                memcpy(captured_packets[packet_idx].data, payload, MOTOR_STATE_SIZE);
                captured_packets[packet_idx].captured = 1;
                packets_captured++;
                
                printf("📦 Captured packet #%d (%d/%d total)\n", 
                       packet_idx, packets_captured, NUM_TEST_PACKETS);
                
                print_packet_comparison(packet_idx, payload);
                
                if (packets_captured == NUM_TEST_PACKETS) {
                    printf("✅ All 10 packets captured!\n");
                    running = 0;
                }
            } else if (packet_idx >= 0) {
                printf("   (duplicate packet #%d, ignoring)\n", packet_idx);
            } else {
                printf("   (unknown packet, ignoring)\n");
            }
        }
    }
    
    // Final analysis
    analyze_all_packets();
    
    printf("\n\nReceived %d total packets, captured %d unique test packets\n", 
           total_packets_received, packets_captured);
    
    close(sock);
    return 0;
}
