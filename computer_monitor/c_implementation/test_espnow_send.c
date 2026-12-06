/*
 * ESP-NOW Command Sender Test
 * Based on: https://github.com/thomasfla/Linux-ESPNOW
 * 
 * This program sends test commands to ESP32 motors using proper
 * 802.11 frames with radiotap headers.
 * 
 * Compile: gcc -o test_espnow_send test_espnow_send.c -Wall
 * Run: sudo ./test_espnow_send wlp1s0 <motor_mac>
 * 
 * Example: sudo ./test_espnow_send wlp1s0 A8:42:E3:CA:2D:E4
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <linux/if_arp.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <assert.h>

// MotorCommand structure (must match ESP32 firmware)
typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    uint8_t control_mode;
    uint16_t seq_num;
    uint32_t timestamp_us;
    float kp;
    float kd;
    float torque_command;
} MotorCommand;

// Parse MAC address string like "A8:42:E3:CA:2D:E4"
int parse_mac(const char *str, uint8_t *mac) {
    int values[6];
    int i;
    
    if (sscanf(str, "%x:%x:%x:%x:%x:%x",
               &values[0], &values[1], &values[2],
               &values[3], &values[4], &values[5]) != 6) {
        return -1;
    }
    
    for (i = 0; i < 6; i++) {
        mac[i] = (uint8_t)values[i];
    }
    
    return 0;
}

int create_raw_socket(char *dev) {
    struct sockaddr_ll s_dest_addr;
    struct ifreq ifr;
    int fd, ifi, rb;

    bzero(&s_dest_addr, sizeof(s_dest_addr));
    bzero(&ifr, sizeof(ifr));

    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd == -1) {
        perror("socket");
        return -1;
    }

    strncpy((char *)ifr.ifr_name, dev, IFNAMSIZ);
    ifi = ioctl(fd, SIOCGIFINDEX, &ifr);
    if (ifi == -1) {
        perror("ioctl SIOCGIFINDEX");
        close(fd);
        return -1;
    }

    s_dest_addr.sll_family = PF_PACKET;
    s_dest_addr.sll_protocol = htons(ETH_P_ALL);
    s_dest_addr.sll_ifindex = ifr.ifr_ifindex;
    s_dest_addr.sll_hatype = ARPHRD_ETHER;
    s_dest_addr.sll_pkttype = PACKET_OTHERHOST;
    s_dest_addr.sll_halen = ETH_ALEN;
    
    // Set broadcast MAC
    memset(s_dest_addr.sll_addr, 0xFF, 6);
    s_dest_addr.sll_addr[6] = 0x00;
    s_dest_addr.sll_addr[7] = 0x00;

    rb = bind(fd, (struct sockaddr *)&s_dest_addr, sizeof(s_dest_addr));
    if (rb == -1) {
        perror("bind");
        close(fd);
        return -1;
    }

    return fd;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <interface> [motor_mac]\n", argv[0]);
        fprintf(stderr, "Example: %s wlp1s0 A8:42:E3:CA:2D:E4\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *dev = argv[1];
    uint8_t dest_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}; // Default: broadcast
    
    if (argc >= 3) {
        if (parse_mac(argv[2], dest_mac) != 0) {
            fprintf(stderr, "Invalid MAC address format\n");
            return EXIT_FAILURE;
        }
    }

    printf("╔═══════════════════════════════════════════════════════════════╗\n");
    printf("║          ESP-NOW Command Sender Test                          ║\n");
    printf("╚═══════════════════════════════════════════════════════════════╝\n");
    printf("\n");
    printf("Interface:     %s\n", dev);
    printf("Destination:   %02X:%02X:%02X:%02X:%02X:%02X\n",
           dest_mac[0], dest_mac[1], dest_mac[2],
           dest_mac[3], dest_mac[4], dest_mac[5]);
    printf("\n");

    int sock_fd = create_raw_socket(dev);
    if (sock_fd == -1) {
        fprintf(stderr, "Could not create raw socket\n");
        return EXIT_FAILURE;
    }

    printf("✓ Socket created\n");
    
    // Get source MAC
    struct ifreq ifr;
    strncpy(ifr.ifr_name, dev, IFNAMSIZ);
    if (ioctl(sock_fd, SIOCGIFHWADDR, &ifr) == -1) {
        perror("ioctl SIOCGIFHWADDR");
        close(sock_fd);
        return EXIT_FAILURE;
    }
    uint8_t *src_mac = (uint8_t *)ifr.ifr_hwaddr.sa_data;
    
    printf("Source MAC:    %02X:%02X:%02X:%02X:%02X:%02X\n",
           src_mac[0], src_mac[1], src_mac[2],
           src_mac[3], src_mac[4], src_mac[5]);
    printf("\n");

    sleep(1);

    printf("Sending test commands (Ctrl+C to stop)...\n\n");

    uint16_t seq = 0;
    
    while (1) {
        uint8_t packet[512];
        int packet_len = 0;
        
        // Radiotap Header (38 bytes)
        uint8_t radiotap_header[] = {
            0x00, 0x00, 0x26, 0x00, 0x2f, 0x40, 0x00, 0xa0, 0x20, 0x08, 0x00, 0xa0, 0x20, 0x08, 0x00, 0x00,
            0xdf, 0x32, 0xfe, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0c, 0x6c, 0x09, 0xc0, 0x00, 0xd3, 0x00,
            0x00, 0x00, 0xd3, 0x00, 0xc7, 0x01
        };
        memcpy(packet, radiotap_header, sizeof(radiotap_header));
        packet_len += sizeof(radiotap_header);
        
        // 802.11 MAC Header (24 bytes)
        packet[packet_len++] = 0xd0;  // Frame Control: Action frame
        packet[packet_len++] = 0x00;
        packet[packet_len++] = 0x3a;  // Duration
        packet[packet_len++] = 0x01;
        
        // Address 1: Destination
        memcpy(packet + packet_len, dest_mac, 6);
        packet_len += 6;
        
        // Address 2: Source
        memcpy(packet + packet_len, src_mac, 6);
        packet_len += 6;
        
        // Address 3: BSSID (use source)
        memcpy(packet + packet_len, src_mac, 6);
        packet_len += 6;
        
        // Sequence Control
        packet[packet_len++] = 0x70;
        packet[packet_len++] = 0x51;
        
        // Action Frame Body
        packet[packet_len++] = 0x7f;  // Category: Vendor Specific
        packet[packet_len++] = 0x18;  // OUI
        packet[packet_len++] = 0xfe;
        packet[packet_len++] = 0x34;
        
        packet[packet_len++] = 0xa2;
        packet[packet_len++] = 0x03;
        packet[packet_len++] = 0x92;
        packet[packet_len++] = 0xb0;
        
        // ESP-NOW Element
        packet[packet_len++] = 0xdd;  // Element ID
        packet[packet_len++] = 4 + sizeof(MotorCommand);  // Length
        packet[packet_len++] = 0x18;  // OUI
        packet[packet_len++] = 0xfe;
        packet[packet_len++] = 0x34;
        packet[packet_len++] = 0x04;  // Type: ESP-NOW
        
        // Create test command
        MotorCommand cmd = {
            .motor_id = 1,
            .control_mode = 1,  // Torque mode
            .seq_num = seq++,
            .timestamp_us = 0,
            .kp = 5.0f,
            .kd = 0.3f,
            .torque_command = 0.5f  // Small test torque
        };
        
        // Add command
        memcpy(packet + packet_len, &cmd, sizeof(MotorCommand));
        packet_len += sizeof(MotorCommand);
        
        // Pad to reasonable size
        while (packet_len < 200) {
            packet[packet_len++] = 0x00;
        }
        
        // Send packet
        ssize_t sent = sendto(sock_fd, packet, packet_len, 0, NULL, 0);
        
        if (sent < 0) {
            perror("sendto");
            break;
        }
        
        printf("Sent #%u: torque=%.2f, kp=%.1f, kd=%.1f (%zd bytes)\n",
               cmd.seq_num, cmd.torque_command, cmd.kp, cmd.kd, sent);
        
        usleep(100000);  // 100ms = 10Hz
    }

    close(sock_fd);
    printf("\n✓ Test complete\n");

    return EXIT_SUCCESS;
}
