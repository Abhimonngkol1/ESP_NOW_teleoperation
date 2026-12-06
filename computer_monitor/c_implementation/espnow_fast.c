/*
 * Fast ESP-NOW Communication Library (C Implementation)
 * Based on Linux-ESPNOW: https://github.com/thomasfla/Linux-ESPNOW
 * 
 * Purpose: Replace slow Python ESPythoNOW with fast C raw sockets
 * Expected performance: ~5ms latency vs ~12ms with Python
 * 
 * Architecture:
 * - Raw PF_PACKET socket for IEEE 802.11 frame injection
 * - BPF filter for ESP-NOW packet reception
 * - Pthread for async RX handling
 * - Python callback via function pointer
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <errno.h>
#include <time.h>

// Socket includes
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>
#include <arpa/inet.h>

#define MAX_PACKET_LEN 256
#define ESPNOW_PAYLOAD_LEN 24
#define WIFI_CHANNEL 1

// CRITICAL: Match ESP32 struct format EXACTLY
// C++ compiler adds natural padding - NO __attribute__((packed))!
typedef struct {
    uint8_t motor_id;      // Offset 0
    uint16_t seq_num;      // Offset 2 (compiler adds 1 pad byte at offset 1)
    uint8_t padding;       // Offset 4
    uint32_t timestamp_us; // Offset 8 (compiler adds 3 pad bytes at offset 5-7)
    float position;        // Offset 12
    float velocity;        // Offset 16
    float torque;          // Offset 20
} MotorState;  // Total: 24 bytes with compiler padding

// Command structure (Computer → ESP32)
typedef struct {
    uint8_t motor_id;      // Offset 0
    uint8_t padding1;      // Offset 1
    float position;        // Offset 4 (compiler adds 2 pad bytes at offset 2-3)
    float velocity;        // Offset 8
    float torque;          // Offset 12
    float timestamp;       // Offset 16
    float reserved;        // Offset 20
} MotorCommand;  // Total: 24 bytes

// BPF filter for ESP-NOW packets
// Filters for: frame_type=0xd0, category=0x7f, OUI=18:fe:34, element_id=0xdd, type=0x4
#define FILTER_LENGTH 21
static struct sock_filter bpfcode[FILTER_LENGTH] = {
    { 0x30, 0, 0, 0x00000003 },  // ldb [3] (radiotap length, 3rd byte)
    { 0x64, 0, 0, 0x00000008 },  // lsh #8
    { 0x7,  0, 0, 0x00000000 },  // tax
    { 0x30, 0, 0, 0x00000002 },  // ldb [2] (radiotap length, 2nd byte)
    { 0x4c, 0, 0, 0x00000000 },  // or x
    { 0x7,  0, 0, 0x00000000 },  // tax (X = radiotap header length)
    { 0x50, 0, 0, 0x00000000 },  // ldb [x + 0] (frame type at radiotap_len + 0)
    { 0x54, 0, 0, 0x000000fc },  // and #0xfc
    { 0x15, 0, 10, 0x000000d0 }, // jeq #0xd0, jump if equal (action frame)
    { 0x40, 0, 0, 0x00000018 },  // ldb [x + 24] (category code)
    { 0x15, 0, 8, 0x0000007f },  // jeq #0x7f (vendor specific)
    { 0x40, 0, 0, 0x00000019 },  // ldb [x + 25] (OUI byte 0)
    { 0x15, 0, 6, 0x00000018 },  // jeq #0x18
    { 0x40, 0, 0, 0x0000001a },  // ldb [x + 26] (OUI byte 1)
    { 0x15, 0, 4, 0x000000fe },  // jeq #0xfe
    { 0x40, 0, 0, 0x0000001b },  // ldb [x + 27] (OUI byte 2)
    { 0x15, 0, 2, 0x00000034 },  // jeq #0x34
    { 0x40, 0, 0, 0x0000001c },  // ldb [x + 28] (element_id)
    { 0x15, 0, 1, 0x000000dd },  // jeq #0xdd
    { 0x6,  0, 0, 0x00040000 },  // ret #262144 (accept packet)
    { 0x6,  0, 0, 0x00000000 },  // ret #0 (reject packet)
};

// Global state
static int sock_fd = -1;
static pthread_t rx_thread;
static volatile int running = 0;
static char interface_name[IFNAMSIZ];

// Lock-free ring buffer for high-performance packet passing (C -> Python)
#define RING_BUFFER_SIZE 2048  // Must be power of 2
typedef struct {
    MotorState state;
    uint8_t src_mac[6];
    uint16_t padding;  // Align to 32 bytes
} RingBufferEntry;

static RingBufferEntry ring_buffer[RING_BUFFER_SIZE];
static volatile uint32_t write_index = 0;  // Only written by C thread
static volatile uint32_t read_index = 0;   // Only written by Python thread

// Python callback function pointer (DEPRECATED - kept for compatibility)
typedef void (*rx_callback_t)(uint8_t motor_id, uint16_t seq_num, uint32_t timestamp_us,
                              float position, float velocity, float torque,
                              uint8_t src_mac[6]);
static rx_callback_t python_callback = NULL;

// Statistics
static uint64_t total_rx = 0;
static uint64_t total_tx = 0;
static uint64_t tx_failures = 0;

// Parse ESP-NOW packet from raw 802.11 frame
// Returns: 0 on success, -1 on parse error
static int parse_espnow_packet(uint8_t *buffer, int len, MotorState *state, uint8_t src_mac[6]) {
    if (len < 60) return -1;  // Minimum 802.11 frame size
    
    // Extract radiotap header length (bytes 2-3, little-endian)
    uint16_t radiotap_len = buffer[2] | (buffer[3] << 8);
    if (radiotap_len < 8 || radiotap_len > len - 40) return -2;
    
    // 802.11 header starts after radiotap
    uint8_t *mac_header = buffer + radiotap_len;
    
    // Verify it's an action frame (type/subtype = 0xd0)
    if ((mac_header[0] & 0xfc) != 0xd0) return -4;
    
    // Extract source MAC address (Address 2, offset 10 in 802.11 header)
    memcpy(src_mac, mac_header + 10, 6);
    
    // Action frame header is at offset 24 in 802.11 frame
    uint8_t *action_header = mac_header + 24;
    
    // Verify vendor specific action (category = 0x7f)
    if (action_header[0] != 0x7f) return -5;
    
    // Verify Espressif OUI (18:fe:34)
    if (action_header[1] != 0x18 || action_header[2] != 0xfe || action_header[3] != 0x34) return -6;
    
    // Verify ESP-NOW type (0x04)
    if (action_header[4] != 0x04) return -7;
    
    // ESP-NOW payload offset (from espnow_receiver.c working code):
    // radiotap + 24 (MAC) + 4 (category/OUI) + 1 (element_id) + 1 (length) + 3 (OUI) + 1 (type) + 4 (version/random)
    // Since mac_header = buffer + radiotap_len, we need: mac_header + (38 - 24) = mac_header + 14
    uint8_t *payload = mac_header + 14;
    int payload_offset = (payload - buffer);
    
    if (payload_offset + ESPNOW_PAYLOAD_LEN > len) return -3;
    
    // Copy payload to struct (compiler will handle padding correctly)
    memcpy(state, payload, ESPNOW_PAYLOAD_LEN);
    
    // Validate motor_id (should be 1 or 2)
    if (state->motor_id == 0 || state->motor_id > 2) return -8;
    
    // Validate position range (should be reasonable, -100 to +100 rad)
    if (state->position < -100.0f || state->position > 100.0f) return -9;
    
    return 0;
}

// Build ESP-NOW packet for transmission
// Returns: total packet length
static int build_espnow_packet(uint8_t *buffer, MotorCommand *cmd, uint8_t dst_mac[6]) {
    int offset = 0;
    
    // Radiotap header (minimal, 8 bytes)
    buffer[offset++] = 0x00;  // Version
    buffer[offset++] = 0x00;  // Padding
    buffer[offset++] = 0x08;  // Length (LSB)
    buffer[offset++] = 0x00;  // Length (MSB)
    buffer[offset++] = 0x00;  // Present flags
    buffer[offset++] = 0x00;
    buffer[offset++] = 0x00;
    buffer[offset++] = 0x00;
    
    // 802.11 MAC header (24 bytes) - Action frame
    buffer[offset++] = 0xd0;  // Frame control: Action frame, no retry
    buffer[offset++] = 0x00;
    buffer[offset++] = 0x00;  // Duration
    buffer[offset++] = 0x00;
    
    // Destination MAC (Address 1)
    memcpy(buffer + offset, dst_mac, 6);
    offset += 6;
    
    // Source MAC (Address 2) - use broadcast for now
    // Python will set this to computer's WiFi MAC
    uint8_t src_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    memcpy(buffer + offset, src_mac, 6);
    offset += 6;
    
    // BSSID (Address 3) - broadcast
    memcpy(buffer + offset, dst_mac, 6);
    offset += 6;
    
    // Sequence control
    buffer[offset++] = 0x00;
    buffer[offset++] = 0x00;
    
    // Action frame header (8 bytes)
    buffer[offset++] = 0x7f;  // Category: Vendor specific
    buffer[offset++] = 0x18;  // OUI byte 0 (Espressif)
    buffer[offset++] = 0xfe;  // OUI byte 1
    buffer[offset++] = 0x34;  // OUI byte 2
    buffer[offset++] = 0x04;  // OUI type (ESP-NOW)
    buffer[offset++] = 0x01;  // Version
    buffer[offset++] = ESPNOW_PAYLOAD_LEN;  // Payload length
    buffer[offset++] = 0x00;  // Reserved
    
    // ESP-NOW payload (24 bytes)
    memcpy(buffer + offset, cmd, ESPNOW_PAYLOAD_LEN);
    offset += ESPNOW_PAYLOAD_LEN;
    
    return offset;
}

// RX thread: continuously receive and parse packets
static void* rx_thread_func(void *arg) {
    uint8_t buffer[MAX_PACKET_LEN];
    MotorState state;
    uint8_t src_mac[6];
    
    printf("[C] RX thread started (lock-free ring buffer mode)\n");
    
    while (running) {
        int len = recvfrom(sock_fd, buffer, MAX_PACKET_LEN, 0, NULL, 0);
        
        if (len < 0) {
            if (running) {
                perror("[C] RX error");
            }
            break;
        }
        
        // Parse packet
        if (parse_espnow_packet(buffer, len, &state, src_mac) == 0) {
            total_rx++;
            
            // Push to lock-free ring buffer (NO GIL overhead!)
            uint32_t next_write = (write_index + 1) & (RING_BUFFER_SIZE - 1);
            
            // Check if buffer full (very rare at 2048 entries)
            if (next_write != read_index) {
                ring_buffer[write_index].state = state;
                memcpy(ring_buffer[write_index].src_mac, src_mac, 6);
                
                // Commit write (atomic on x86/ARM)
                write_index = next_write;
            }
            // If buffer full, drop packet (parse_errors not incremented for drops)
        }
    }
    
    printf("[C] RX thread stopped\n");
    return NULL;
}

// ============================================================================
// PUBLIC API (called from Python via ctypes)
// ============================================================================

// Initialize ESP-NOW communication
// interface: e.g., "wlp1s0"
// Returns: 0 on success, -1 on error
int espnow_init(const char *interface) {
    strncpy(interface_name, interface, IFNAMSIZ - 1);
    interface_name[IFNAMSIZ - 1] = '\0';
    
    printf("[C] Initializing ESP-NOW on interface: %s\n", interface);
    
    // Create raw socket
    sock_fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (sock_fd == -1) {
        perror("[C] Failed to create socket (need sudo?)");
        return -1;
    }
    
    // Get interface index
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, interface, IFNAMSIZ - 1);
    if (ioctl(sock_fd, SIOCGIFINDEX, &ifr) == -1) {
        perror("[C] Failed to get interface index");
        close(sock_fd);
        return -1;
    }
    
    // Bind socket to interface
    struct sockaddr_ll sll;
    memset(&sll, 0, sizeof(sll));
    sll.sll_family = PF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_protocol = htons(ETH_P_ALL);
    
    if (bind(sock_fd, (struct sockaddr *)&sll, sizeof(sll)) == -1) {
        perror("[C] Failed to bind socket");
        close(sock_fd);
        return -1;
    }
    
    // Attach BPF filter
    struct sock_fprog bpf = {FILTER_LENGTH, bpfcode};
    if (setsockopt(sock_fd, SOL_SOCKET, SO_ATTACH_FILTER, &bpf, sizeof(bpf)) == -1) {
        perror("[C] Failed to attach BPF filter");
        close(sock_fd);
        return -1;
    }
    
    printf("[C] ✓ Socket created and BPF filter attached\n");
    printf("[C] ✓ MotorState size: %lu bytes\n", sizeof(MotorState));
    printf("[C] ✓ MotorCommand size: %lu bytes\n", sizeof(MotorCommand));
    
    // Start RX thread
    running = 1;
    if (pthread_create(&rx_thread, NULL, rx_thread_func, NULL) != 0) {
        perror("[C] Failed to create RX thread");
        close(sock_fd);
        return -1;
    }
    
    printf("[C] ✓ RX thread started\n");
    return 0;
}

// Register Python callback for received packets (DEPRECATED - use espnow_poll instead)
void espnow_set_callback(rx_callback_t callback) {
    python_callback = callback;
    printf("[C] ⚠️  Callback mode (slow): %p\n", (void*)callback);
    printf("[C] ⚠️  Recommended: Use espnow_poll() for 2x better performance!\n");
}

// Poll ring buffer for received packets (FAST - no GIL overhead!)
// Returns: number of packets retrieved (0 if none available)
// max_packets: maximum packets to retrieve per call
int espnow_poll(MotorState *states_out, uint8_t (*macs_out)[6], int max_packets) {
    int count = 0;
    
    while (count < max_packets && read_index != write_index) {
        // Read from ring buffer
        states_out[count] = ring_buffer[read_index].state;
        memcpy(macs_out[count], ring_buffer[read_index].src_mac, 6);
        
        // Advance read index (atomic on x86/ARM)
        read_index = (read_index + 1) & (RING_BUFFER_SIZE - 1);
        count++;
    }
    
    return count;
}

// Send ESP-NOW packet
// Returns: 0 on success, -1 on error
int espnow_send(uint8_t motor_id, float position, float velocity, float torque,
                float timestamp, uint8_t dst_mac[6]) {
    if (sock_fd == -1) {
        fprintf(stderr, "[C] Not initialized!\n");
        return -1;
    }
    
    // Build command
    MotorCommand cmd;
    cmd.motor_id = motor_id;
    cmd.padding1 = 0;
    cmd.position = position;
    cmd.velocity = velocity;
    cmd.torque = torque;
    cmd.timestamp = timestamp;
    cmd.reserved = 0.0f;
    
    // Build packet
    uint8_t packet[MAX_PACKET_LEN];
    int packet_len = build_espnow_packet(packet, &cmd, dst_mac);
    
    // Send packet
    struct sockaddr_ll sll;
    memset(&sll, 0, sizeof(sll));
    sll.sll_family = PF_PACKET;
    sll.sll_ifindex = if_nametoindex(interface_name);
    sll.sll_halen = 6;
    memcpy(sll.sll_addr, dst_mac, 6);
    
    int sent = sendto(sock_fd, packet, packet_len, 0,
                      (struct sockaddr *)&sll, sizeof(sll));
    
    if (sent < 0) {
        tx_failures++;
        return -1;
    }
    
    total_tx++;
    return 0;
}

// Get statistics (for debugging)
void espnow_get_stats(uint64_t *rx, uint64_t *tx, uint64_t *tx_fail) {
    *rx = total_rx;
    *tx = total_tx;
    *tx_fail = tx_failures;
}

// Shutdown
void espnow_shutdown(void) {
    printf("[C] Shutting down...\n");
    
    running = 0;
    
    if (sock_fd != -1) {
        // Wake up RX thread by closing socket
        shutdown(sock_fd, SHUT_RDWR);
        pthread_join(rx_thread, NULL);
        close(sock_fd);
        sock_fd = -1;
    }
    
    printf("[C] Stats: RX=%lu TX=%lu TX_FAIL=%lu\n", total_rx, total_tx, tx_failures);
    printf("[C] Shutdown complete\n");
}
