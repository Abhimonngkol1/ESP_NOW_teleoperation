/*
 * ESP-NOW Struct Debug Receiver
 * 
 * This is a specialized receiver to capture and analyze raw ESP-NOW packets
 * for reverse-engineering the exact struct layout used by ESP32.
 *
 * Compile: gcc -o struct_debug_receiver struct_debug_receiver.c -O3 -Wall
 * Run: sudo ./struct_debug_receiver wlp1s0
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

void signal_handler(int sig) {
    (void)sig;
    running = 0;
}

// Parse test packet with known values
void analyze_test_packet(uint8_t *payload, int size) {
    printf("\n");
    printf("╔════════════════════════════════════════════════════════════════════╗\n");
    printf("║                   ESP-NOW TEST PACKET ANALYSIS                     ║\n");
    printf("╚════════════════════════════════════════════════════════════════════╝\n\n");
    
    printf("Payload size: %d bytes\n\n", size);
    
    // Print raw bytes in hex
    printf("──────────────────────────────────────────────────────────────────────\n");
    printf("RAW BYTES (hex):\n");
    printf("──────────────────────────────────────────────────────────────────────\n");
    for (int i = 0; i < size; i++) {
        printf("%02X ", payload[i]);
        if ((i + 1) % 8 == 0) printf(" │ ");
        if ((i + 1) % 16 == 0) printf("\n");
    }
    if (size % 16 != 0) printf("\n");
    printf("\n");
    
    // Expected test values
    printf("──────────────────────────────────────────────────────────────────────\n");
    printf("EXPECTED TEST VALUES:\n");
    printf("──────────────────────────────────────────────────────────────────────\n");
    printf("motor_id:     0xAA (170)\n");
    printf("seq_num:      0xBBCC (48076) - little endian: CC BB\n");
    printf("padding:      0xDD (221)\n");
    printf("timestamp_us: 0xEEEEEEEE (4008636142) - little endian: EE EE EE EE\n");
    printf("position:     1.5  - IEEE 754: 3F C0 00 00 (little endian: 00 00 C0 3F)\n");
    printf("velocity:     2.5  - IEEE 754: 40 20 00 00 (little endian: 00 00 20 40)\n");
    printf("torque:       3.5  - IEEE 754: 40 60 00 00 (little endian: 00 00 60 40)\n");
    printf("\n");
    
    // Byte-by-byte analysis
    printf("──────────────────────────────────────────────────────────────────────\n");
    printf("BYTE-BY-BYTE FIELD IDENTIFICATION:\n");
    printf("──────────────────────────────────────────────────────────────────────\n");
    
    // Look for known values
    for (int i = 0; i < size; i++) {
        printf("Byte %2d: 0x%02X (%3u) │ ", i, payload[i], payload[i]);
        
        // Check what this byte might be
        if (payload[i] == 0xAA) {
            printf("✓ motor_id\n");
        } else if (i < size - 1 && payload[i] == 0xCC && payload[i+1] == 0xBB) {
            printf("✓ seq_num (LSB)\n");
        } else if (i > 0 && payload[i] == 0xBB && payload[i-1] == 0xCC) {
            printf("✓ seq_num (MSB)\n");
        } else if (payload[i] == 0xDD) {
            printf("✓ padding byte\n");
        } else if (payload[i] == 0xEE) {
            printf("✓ timestamp_us byte\n");
        } else if (i < size - 3) {
            // Check for float patterns
            uint32_t val;
            memcpy(&val, &payload[i], 4);
            float f;
            memcpy(&f, &val, 4);
            
            if (val == 0x3FC00000 || (payload[i] == 0x00 && payload[i+1] == 0x00 && 
                payload[i+2] == 0xC0 && payload[i+3] == 0x3F)) {
                printf("✓ position (1.5)\n");
            } else if (val == 0x40200000 || (payload[i] == 0x00 && payload[i+1] == 0x00 && 
                       payload[i+2] == 0x20 && payload[i+3] == 0x40)) {
                printf("✓ velocity (2.5)\n");
            } else if (val == 0x40600000 || (payload[i] == 0x00 && payload[i+1] == 0x00 && 
                       payload[i+2] == 0x60 && payload[i+3] == 0x40)) {
                printf("✓ torque (3.5)\n");
            } else if (payload[i] == 0x00) {
                printf("  (padding or part of multi-byte value)\n");
            } else {
                printf("  (unknown)\n");
            }
        } else {
            printf("  (unknown)\n");
        }
    }
    
    printf("\n");
    printf("──────────────────────────────────────────────────────────────────────\n");
    printf("STRUCT LAYOUT RECONSTRUCTION:\n");
    printf("──────────────────────────────────────────────────────────────────────\n");
    
    // Try to deduce the struct layout
    printf("\nBased on the byte pattern above, the C struct should be:\n\n");
    printf("typedef struct __attribute__((packed)) {\n");
    
    // Find positions of known markers
    int motor_id_pos = -1, seq_num_pos = -1, padding_pos = -1, timestamp_pos = -1;
    int position_pos = -1, velocity_pos = -1, torque_pos = -1;
    
    for (int i = 0; i < size; i++) {
        if (payload[i] == 0xAA && motor_id_pos == -1) motor_id_pos = i;
        if (i < size-1 && payload[i] == 0xCC && payload[i+1] == 0xBB && seq_num_pos == -1) seq_num_pos = i;
        if (payload[i] == 0xDD && padding_pos == -1) padding_pos = i;
        if (payload[i] == 0xEE && timestamp_pos == -1) timestamp_pos = i;
    }
    
    // Look for floats
    for (int i = 0; i < size - 3; i++) {
        if (payload[i] == 0x00 && payload[i+1] == 0x00 && 
            payload[i+2] == 0xC0 && payload[i+3] == 0x3F && position_pos == -1) position_pos = i;
        if (payload[i] == 0x00 && payload[i+1] == 0x00 && 
            payload[i+2] == 0x20 && payload[i+3] == 0x40 && velocity_pos == -1) velocity_pos = i;
        if (payload[i] == 0x00 && payload[i+1] == 0x00 && 
            payload[i+2] == 0x60 && payload[i+3] == 0x40 && torque_pos == -1) torque_pos = i;
    }
    
    // Print struct layout
    int current_offset = 0;
    while (current_offset < size) {
        if (current_offset == motor_id_pos) {
            printf("    uint8_t motor_id;      // Offset %d\n", current_offset);
            current_offset += 1;
        } else if (current_offset == seq_num_pos) {
            printf("    uint16_t seq_num;      // Offset %d\n", current_offset);
            current_offset += 2;
        } else if (current_offset == padding_pos) {
            printf("    uint8_t padding;       // Offset %d\n", current_offset);
            current_offset += 1;
        } else if (current_offset == timestamp_pos) {
            printf("    uint32_t timestamp_us; // Offset %d\n", current_offset);
            current_offset += 4;
        } else if (current_offset == position_pos) {
            printf("    float position;        // Offset %d\n", current_offset);
            current_offset += 4;
        } else if (current_offset == velocity_pos) {
            printf("    float velocity;        // Offset %d\n", current_offset);
            current_offset += 4;
        } else if (current_offset == torque_pos) {
            printf("    float torque;          // Offset %d\n", current_offset);
            current_offset += 4;
        } else {
            // Padding byte
            printf("    uint8_t _pad%d;         // Offset %d (alignment padding)\n", 
                   current_offset, current_offset);
            current_offset += 1;
        }
    }
    
    printf("} MotorState;  // Total: %d bytes\n\n", size);
    
    printf("╔════════════════════════════════════════════════════════════════════╗\n");
    printf("║                      END OF ANALYSIS                               ║\n");
    printf("╚════════════════════════════════════════════════════════════════════╝\n\n");
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: %s <interface>\n", argv[0]);
        printf("Example: sudo %s wlp1s0\n", argv[0]);
        return 1;
    }
    
    char *ifname = argv[1];
    
    printf("╔════════════════════════════════════════════════════════════════════╗\n");
    printf("║            ESP-NOW Struct Debug Receiver                           ║\n");
    printf("╠════════════════════════════════════════════════════════════════════╣\n");
    printf("║  Interface: %-54s  ║\n", ifname);
    printf("║  Waiting for ESP32 test packets...                                 ║\n");
    printf("║  Press Ctrl+C to exit                                              ║\n");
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
    int packet_count = 0;
    
    while (running) {
        int len = recv(sock, buffer, MAX_PACKET_LEN, 0);
        if (len < 0) {
            if (running) perror("recv");
            break;
        }
        
        packet_count++;
        
        // Get radiotap header length
        int radiotap_len = buffer[2] | (buffer[3] << 8);
        
        // ESP-NOW data starts at: radiotap + 24 (MAC header) + 4 (category/OUI) + 
        //                         1 (element ID) + 1 (length) + 3 (OUI) + 1 (type) + 4 (version/random)
        int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;  // = radiotap_len + 38
        
        // Calculate payload size (rest of packet after data_offset)
        int payload_size = len - data_offset;
        
        if (payload_size > 0 && payload_size < 250) {  // Sanity check
            uint8_t *payload = &buffer[data_offset];
            
            printf("📦 Packet #%d received (%d bytes payload)\n", packet_count, payload_size);
            
            // Get source MAC (at radiotap_len + 10)
            uint8_t *src_mac = &buffer[radiotap_len + 10];
            printf("   Source MAC: %02X:%02X:%02X:%02X:%02X:%02X\n\n",
                   src_mac[0], src_mac[1], src_mac[2], src_mac[3], src_mac[4], src_mac[5]);
            
            // Analyze the packet
            analyze_test_packet(payload, payload_size);
            
            printf("Press Ctrl+C to exit, or waiting for next packet...\n\n");
        }
    }
    
    printf("\n\nReceived %d packets total\n", packet_count);
    close(sock);
    return 0;
}
