/*
 * Standalone ESP-NOW Transmission Test
 * Based on Linux-ESPNOW example and your bilateral_teleop_full_c.c
 * 
 * This sends a simple test command to an ESP32 using ESP-NOW over WiFi monitor mode
 * 
 * Compile: gcc -o test_espnow_tx test_espnow_tx.c -O2 -Wall
 * Run: sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4
 */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <arpa/inet.h>

#define MAX_PACKET_LEN 1000

// Motor command structure (must match ESP32)
typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    float torque_cmd;
} MotorCommand;

int parse_mac(const char *mac_str, uint8_t *mac) {
    return sscanf(mac_str, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
                  &mac[0], &mac[1], &mac[2], &mac[3], &mac[4], &mac[5]) == 6;
}

void print_mac(const char *label, uint8_t *mac) {
    printf("%s: %02X:%02X:%02X:%02X:%02X:%02X\n",
           label, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void print_hex(const char *label, uint8_t *data, int len) {
    printf("%s (%d bytes): ", label, len);
    for (int i = 0; i < len; i++) {
        printf("%02X ", data[i]);
        if ((i + 1) % 16 == 0) printf("\n                 ");
    }
    printf("\n");
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        printf("Usage: %s <interface> <dest_mac>\n", argv[0]);
        printf("Example: sudo %s wlp1s0 A8:42:E3:CA:2D:E4\n", argv[0]);
        return 1;
    }

    char *interface = argv[1];
    uint8_t dst_mac[6];
    
    if (!parse_mac(argv[2], dst_mac)) {
        fprintf(stderr, "Invalid MAC address format\n");
        return 1;
    }

    // Create raw socket
    int sockfd = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (sockfd < 0) {
        perror("socket");
        fprintf(stderr, "Failed to create socket. Are you running as root?\n");
        return 1;
    }

    // Get interface index and MAC
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, interface, IFNAMSIZ - 1);
    
    if (ioctl(sockfd, SIOCGIFINDEX, &ifr) < 0) {
        perror("SIOCGIFINDEX");
        close(sockfd);
        return 1;
    }
    int ifindex = ifr.ifr_ifindex;

    // Get interface MAC
    if (ioctl(sockfd, SIOCGIFHWADDR, &ifr) < 0) {
        perror("SIOCGIFHWADDR");
        close(sockfd);
        return 1;
    }
    uint8_t *src_mac = (uint8_t *)ifr.ifr_hwaddr.sa_data;

    // Bind socket to interface
    struct sockaddr_ll sll;
    memset(&sll, 0, sizeof(sll));
    sll.sll_family = AF_PACKET;
    sll.sll_ifindex = ifindex;
    sll.sll_protocol = htons(ETH_P_ALL);
    
    if (bind(sockfd, (struct sockaddr *)&sll, sizeof(sll)) < 0) {
        perror("bind");
        close(sockfd);
        return 1;
    }

    printf("=== ESP-NOW Transmission Test ===\n");
    printf("Interface: %s\n", interface);
    print_mac("Source MAC", src_mac);
    print_mac("Dest MAC  ", dst_mac);
    printf("\n");

    // Prepare motor command
    MotorCommand cmd;
    cmd.motor_id = 1;
    cmd.torque_cmd = 0.5f;  // 0.5 Nm test command
    
    printf("Sending command: motor_id=%d, torque=%.3f Nm\n", cmd.motor_id, cmd.torque_cmd);

    // Build packet
    uint8_t packet[MAX_PACKET_LEN];
    int packet_len = 0;

    // Radiotap Header (38 bytes) - from Linux-ESPNOW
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

    // Address 1: Destination MAC
    memcpy(packet + packet_len, dst_mac, 6);
    packet_len += 6;

    // Address 2: Source MAC
    memcpy(packet + packet_len, src_mac, 6);
    packet_len += 6;

    // Address 3: BSSID (use broadcast for ESP-NOW!)
    uint8_t bssid[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    memcpy(packet + packet_len, bssid, 6);
    packet_len += 6;

    // Sequence Control
    packet[packet_len++] = 0x70;
    packet[packet_len++] = 0x51;

    // Action Frame Body - ESP-NOW Vendor Specific
    packet[packet_len++] = 0x7f;  // Category: Vendor Specific (127)

    // OUI: 0x18fe34 (Espressif)
    packet[packet_len++] = 0x18;
    packet[packet_len++] = 0xfe;
    packet[packet_len++] = 0x34;

    // Vendor Specific Content (from Linux-ESPNOW example)
    packet[packet_len++] = 0xa2;
    packet[packet_len++] = 0x03;
    packet[packet_len++] = 0x92;
    packet[packet_len++] = 0xb0;

    // Element ID for ESP-NOW
    packet[packet_len++] = 0xdd;  // Element ID: Vendor Specific
    packet[packet_len++] = 5 + sizeof(MotorCommand);  // Length: OUI(3) + Type(1) + Version(1) + Data

    // OUI again
    packet[packet_len++] = 0x18;
    packet[packet_len++] = 0xfe;
    packet[packet_len++] = 0x34;

    // ESP-NOW Type
    packet[packet_len++] = 0x04;  // Type 4 = ESP-NOW data
    packet[packet_len++] = 0x01;  // Version byte (Python adds this!)

    // Add command payload
    memcpy(packet + packet_len, &cmd, sizeof(MotorCommand));
    packet_len += sizeof(MotorCommand);

    // Pad to minimum size
    while (packet_len < 200) {
        packet[packet_len++] = 0x00;
    }

    printf("\nPacket structure:\n");
    print_hex("Radiotap", packet, 38);
    print_hex("802.11 Header", packet + 38, 24);
    print_hex("ESP-NOW Header", packet + 62, 19);
    print_hex("Command Payload", packet + 81, sizeof(MotorCommand));
    printf("Total packet length: %d bytes\n\n", packet_len);

    // Send packet
    printf("Sending packet...\n");
    ssize_t sent = sendto(sockfd, packet, packet_len, 0, NULL, 0);

    if (sent < 0) {
        perror("sendto");
        close(sockfd);
        return 1;
    }

    printf("✓ Sent %zd bytes successfully!\n", sent);
    printf("\nCheck ESP32 serial output to see if packet was received.\n");
    printf("If not received, check:\n");
    printf("  1. Interface in monitor mode: iwconfig %s\n", interface);
    printf("  2. ESP32 MAC address is correct\n");
    printf("  3. ESP32 is on same WiFi channel\n");
    printf("  4. ESP-NOW initialized on ESP32\n");

    close(sockfd);
    return 0;
}
