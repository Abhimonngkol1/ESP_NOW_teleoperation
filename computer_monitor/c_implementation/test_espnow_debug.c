/*
 * Quick ESP-NOW Debug - Show what packets we're receiving
 * 
 * Compile: gcc -o test_espnow_debug test_espnow_debug.c -O3
 * Run: sudo ./test_espnow_debug wlp1s0
 */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>
#include <errno.h>

#define MAX_PACKET_LEN 1000
static volatile int running = 1;

// BPF filter for ESP-NOW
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

void signal_handler(int sig) {
    running = 0;
}

void print_hex(const uint8_t *data, int len) {
    for (int i = 0; i < len && i < 64; i++) {
        printf("%02X ", data[i]);
        if ((i + 1) % 16 == 0) printf("\n");
    }
    if (len % 16 != 0) printf("\n");
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: %s <interface>\n", argv[0]);
        return 1;
    }

    const char *iface = argv[1];
    signal(SIGINT, signal_handler);

    // Create socket
    int sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (sock < 0) {
        perror("socket");
        return 1;
    }

    // Get interface index
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, iface, IFNAMSIZ - 1);
    if (ioctl(sock, SIOCGIFINDEX, &ifr) < 0) {
        perror("ioctl");
        close(sock);
        return 1;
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
        return 1;
    }

    // Apply BPF filter
    struct sock_fprog bpf = {
        .len = FILTER_LENGTH,
        .filter = bpfcode,
    };
    if (setsockopt(sock, SOL_SOCKET, SO_ATTACH_FILTER, &bpf, sizeof(bpf)) < 0) {
        perror("setsockopt SO_ATTACH_FILTER");
        close(sock);
        return 1;
    }

    printf("Listening on %s for ESP-NOW packets...\n", iface);
    printf("Will show first 10 packets in detail.\n\n");

    uint8_t buffer[MAX_PACKET_LEN];
    int packet_count = 0;

    while (running) {
        int len = recvfrom(sock, buffer, sizeof(buffer), 0, NULL, NULL);
        if (len < 0) {
            if (errno == EINTR) break;
            continue;
        }

        packet_count++;
        
        if (packet_count <= 10) {
            printf("═══════════════════════════════════════════════════════\n");
            printf("Packet #%d (length: %d bytes)\n", packet_count, len);
            
            // Frame control
            printf("Frame Control: 0x%02X%02X\n", buffer[0], buffer[1]);
            
            // MAC addresses (802.11 format)
            printf("Receiver:  %02X:%02X:%02X:%02X:%02X:%02X\n",
                   buffer[4], buffer[5], buffer[6], buffer[7], buffer[8], buffer[9]);
            printf("Source:    %02X:%02X:%02X:%02X:%02X:%02X\n",
                   buffer[10], buffer[11], buffer[12], buffer[13], buffer[14], buffer[15]);
            printf("BSSID:     %02X:%02X:%02X:%02X:%02X:%02X\n",
                   buffer[16], buffer[17], buffer[18], buffer[19], buffer[20], buffer[21]);
            
            // Look for ESP-NOW vendor-specific element
            int found_espnow = 0;
            if (len >= 50) {
                const uint8_t *ptr = buffer + 24;
                const uint8_t *end = buffer + len;
                
                while (ptr + 6 < end) {
                    uint8_t eid = ptr[0];
                    uint8_t elen = ptr[1];
                    
                    if (eid == 0xDD && elen >= 23) {
                        const uint8_t *oui = ptr + 2;
                        if (oui[0] == 0x18 && oui[1] == 0xFE && oui[2] == 0x34 && oui[3] == 0x04) {
                            printf("✅ Found ESP-NOW element at offset %ld\n", ptr - buffer);
                            printf("   OUI: %02X:%02X:%02X, Type: %02X\n", oui[0], oui[1], oui[2], oui[3]);
                            printf("   Data length: %d bytes\n", elen - 4);
                            
                            const uint8_t *data = oui + 4;
                            int data_len = elen - 4;
                            
                            if (data_len >= 20) {
                                printf("   Motor ID: %d\n", data[0]);
                                uint16_t seq = data[1] | (data[2] << 8);
                                printf("   Seq Num: %u\n", seq);
                                printf("   Data (first 20 bytes):\n   ");
                                for (int i = 0; i < 20; i++) {
                                    printf("%02X ", data[i]);
                                }
                                printf("\n");
                            }
                            found_espnow = 1;
                            break;
                        }
                    }
                    
                    ptr += 2 + elen;
                }
            }
            
            if (!found_espnow) {
                printf("❌ No ESP-NOW element found\n");
                printf("First 64 bytes of packet:\n");
                print_hex(buffer, len);
            }
            
            printf("\n");
        } else if (packet_count % 100 == 0) {
            printf("Received %d packets...\n", packet_count);
        }
    }

    printf("\nTotal packets received: %d\n", packet_count);
    close(sock);
    return 0;
}
