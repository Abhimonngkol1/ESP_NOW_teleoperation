/*
 * Minimal RX-only test - to isolate if TX thread is causing packet loss
 * This is identical to espnow_receiver.c but with the same data structures
 * as bilateral_teleop_full_c.c
 *
 * Compile: gcc -o test_rx_only test_rx_only.c -O3 -Wall
 * Run: sudo ./test_rx_only wlp1s0
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>

#define MAX_PACKET_LEN 1000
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

typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    uint8_t padding1;
    uint16_t seq_num;
    uint8_t padding2[4];
    uint32_t timestamp_us;
    float position;
    float velocity;
    float torque;
} MotorState;

static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};
static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};

static volatile int running = 1;
static uint64_t total_packets = 0;
static uint64_t motor1_packets = 0;
static uint64_t motor2_packets = 0;

void signal_handler(int sig) {
    (void)sig;
    running = 0;
}

double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

void extract_mac(uint8_t *packet, int radiotap_len, uint8_t *mac) {
    memcpy(mac, packet + radiotap_len + 10, 6);
}

int mac_equals(uint8_t *mac1, uint8_t *mac2) {
    return memcmp(mac1, mac2, 6) == 0;
}

int parse_espnow_data(uint8_t *packet, int len, MotorState *state, uint8_t *src_mac) {
    int radiotap_len = packet[2] | (packet[3] << 8);
    
    if (radiotap_len < 0 || radiotap_len > len - 50) {
        return -1;
    }
    
    extract_mac(packet, radiotap_len, src_mac);
    int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;
    
    if (data_offset + (int)sizeof(MotorState) > len) {
        return -2;
    }
    
    memcpy(state, packet + data_offset, sizeof(MotorState));
    return 0;
}

int create_raw_socket(char *dev, struct sock_fprog *bpf) {
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi, rb, attach_filter;

    bzero(&sll, sizeof(sll));
    bzero(&ifr, sizeof(ifr));

    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd == -1) {
        perror("Failed to create socket");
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

    rb = bind(fd, (struct sockaddr *)&sll, sizeof(sll));
    if (rb == -1) {
        perror("Failed to bind socket");
        close(fd);
        return -1;
    }

    // NO timeout - just like espnow_receiver.c
    // NO buffer size changes - just like espnow_receiver.c

    attach_filter = setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf));
    if (attach_filter == -1) {
        perror("Failed to attach BPF filter");
        close(fd);
        return -1;
    }

    return fd;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: sudo %s <interface>\n", argv[0]);
        return 1;
    }

    char *dev = argv[1];
    uint8_t buff[MAX_PACKET_LEN];
    struct sock_fprog bpf = {FILTER_LENGTH, bpfcode};
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    printf("=================================================\n");
    printf("Test: RX Only (No TX, No Threads)\n");
    printf("=================================================\n");
    printf("Interface: %s\n", dev);
    printf("This should work EXACTLY like espnow_receiver.c\n\n");
    
    int sock_fd = create_raw_socket(dev, &bpf);
    if (sock_fd == -1) {
        return 1;
    }

    printf("✓ Socket created\n");
    printf("✓ Waiting for packets...\n\n");

    double start_time = get_time_seconds();
    double last_print = start_time;
    uint64_t last_total = 0;

    // Main loop - IDENTICAL to espnow_receiver.c
    while (running) {
        int len = recvfrom(sock_fd, buff, MAX_PACKET_LEN, 0, NULL, 0);

        if (len < 0) {
            if (running) {
                perror("Socket receive failed");
            }
            break;
        }

        total_packets++;
        
        MotorState state;
        uint8_t src_mac[6];
        
        int result = parse_espnow_data(buff, len, &state, src_mac);
        
        if (result == 0) {
            if (mac_equals(src_mac, MOTOR1_MAC)) {
                motor1_packets++;
            } else if (mac_equals(src_mac, MOTOR2_MAC)) {
                motor2_packets++;
            }
            
            if (total_packets <= 20) {
                printf("Packet #%lu: MAC %02X:%02X:***:%02X | Motor %u, Seq %u\n",
                       total_packets,
                       src_mac[0], src_mac[1], src_mac[5],
                       state.motor_id, state.seq_num);
            }
        }
        
        // Print rate every second
        double now = get_time_seconds();
        if (now - last_print >= 1.0) {
            uint64_t pkt_this_sec = total_packets - last_total;
            printf("[%.0fs] Total: %lu (%.1f pkt/s) | M1: %lu | M2: %lu\n",
                   now - start_time,
                   total_packets,
                   pkt_this_sec / (now - last_print),
                   motor1_packets, motor2_packets);
            last_print = now;
            last_total = total_packets;
        }
    }

    printf("\n\n✅ Test complete\n");
    printf("Total packets: %lu\n", total_packets);
    printf("Motor 1: %lu\n", motor1_packets);
    printf("Motor 2: %lu\n", motor2_packets);
    
    close(sock_fd);
    return 0;
}
