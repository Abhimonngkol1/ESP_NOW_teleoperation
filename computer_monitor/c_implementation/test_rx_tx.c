/*
 * Test: RX + TX threads (no control logic)
 * To isolate if TX thread is causing RX to stop
 *
 * Compile: gcc -o test_rx_tx test_rx_tx.c -O3 -Wall -lpthread
 * Run: sudo ./test_rx_tx wlp1s0
 */

#define _POSIX_C_SOURCE 199309L
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <pthread.h>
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

typedef struct __attribute__((packed)) {
    uint8_t motor_id;
    uint8_t padding1;
    uint8_t padding2;
    uint8_t padding3;
    float position;
    float velocity;
    float torque;
    float timestamp;
    float reserved;
} MotorCommand;

static uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};
static uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};
static uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static volatile int running = 1;
static uint64_t total_rx_packets = 0;
static uint64_t motor1_packets = 0;
static uint64_t motor2_packets = 0;
static uint64_t total_tx_packets = 0;

static int sockfd_rx = -1;
static int sockfd_tx = -1;
static int ifindex = -1;

static pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;

void signal_handler(int sig) {
    (void)sig;
    running = 0;
}

double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

uint64_t get_time_us() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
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

    attach_filter = setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf));
    if (attach_filter == -1) {
        perror("Failed to attach BPF filter");
        close(fd);
        return -1;
    }

    return fd;
}

int create_tx_socket(char *dev, int *out_ifindex) {
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi, rb;

    bzero(&sll, sizeof(sll));
    bzero(&ifr, sizeof(ifr));

    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd == -1) {
        perror("Failed to create TX socket");
        return -1;
    }

    strncpy((char *)ifr.ifr_name, dev, IFNAMSIZ);
    ifi = ioctl(fd, SIOCGIFINDEX, &ifr);
    if (ifi == -1) {
        perror("Failed to get interface index for TX");
        close(fd);
        return -1;
    }

    *out_ifindex = ifr.ifr_ifindex;

    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_family = PF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_pkttype = PACKET_HOST;

    rb = bind(fd, (struct sockaddr *)&sll, sizeof(sll));
    if (rb == -1) {
        perror("Failed to bind TX socket");
        close(fd);
        return -1;
    }

    return fd;
}

// RX thread
void *rx_thread_func(void *arg) {
    (void)arg;
    
    uint8_t buff[MAX_PACKET_LEN];
    double start_time = get_time_seconds();
    double last_print = start_time;
    uint64_t last_total = 0;

    printf("[RX Thread] Started\n");

    while (running) {
        int len = recvfrom(sockfd_rx, buff, MAX_PACKET_LEN, 0, NULL, 0);

        if (len < 0) {
            if (running) {
                perror("[RX] Socket receive failed");
            }
            break;
        }

        pthread_mutex_lock(&stats_mutex);
        total_rx_packets++;
        uint64_t pkt_num = total_rx_packets;
        pthread_mutex_unlock(&stats_mutex);
        
        MotorState state;
        uint8_t src_mac[6];
        
        int result = parse_espnow_data(buff, len, &state, src_mac);
        
        if (result == 0) {
            pthread_mutex_lock(&stats_mutex);
            if (mac_equals(src_mac, MOTOR1_MAC)) {
                motor1_packets++;
            } else if (mac_equals(src_mac, MOTOR2_MAC)) {
                motor2_packets++;
            }
            pthread_mutex_unlock(&stats_mutex);
            
            if (pkt_num <= 20) {
                printf("[RX] Packet #%lu: MAC %02X:%02X:***:%02X | Motor %u, Seq %u\n",
                       pkt_num,
                       src_mac[0], src_mac[1], src_mac[5],
                       state.motor_id, state.seq_num);
            }
        }
        
        // Print rate every second
        double now = get_time_seconds();
        if (now - last_print >= 1.0) {
            pthread_mutex_lock(&stats_mutex);
            uint64_t pkt_this_sec = total_rx_packets - last_total;
            printf("[%.0fs] RX: %lu (%.1f pkt/s) | M1: %lu | M2: %lu | TX: %lu\n",
                   now - start_time,
                   total_rx_packets,
                   pkt_this_sec / (now - last_print),
                   motor1_packets, motor2_packets, total_tx_packets);
            last_total = total_rx_packets;
            pthread_mutex_unlock(&stats_mutex);
            last_print = now;
        }
    }

    printf("[RX Thread] Exiting\n");
    return NULL;
}

// TX thread - sends dummy commands at 250Hz
void *tx_thread_func(void *arg) {
    (void)arg;
    
    printf("[TX Thread] Started (250Hz send rate)\n");
    
    struct timespec sleep_time;
    sleep_time.tv_sec = 0;
    sleep_time.tv_nsec = 4000000;  // 4ms = 250Hz
    
    // ESP-NOW packet structure
    uint8_t packet[500];
    int radiotap_len = 26;
    
    while (running) {
        // Build dummy command
        MotorCommand cmd = {
            .motor_id = 1,
            .padding1 = 0,
            .padding2 = 0,
            .padding3 = 0,
            .position = 0.0f,
            .velocity = 0.0f,
            .torque = 0.0f,
            .timestamp = (float)get_time_us(),
            .reserved = 0.0f
        };
        
        // Send to broadcast (simulating real TX)
        struct sockaddr_ll socket_address;
        memset(&socket_address, 0, sizeof(socket_address));
        socket_address.sll_ifindex = ifindex;
        socket_address.sll_halen = ETH_ALEN;
        memcpy(socket_address.sll_addr, BROADCAST_MAC, 6);
        
        // Build minimal ESP-NOW packet (won't actually work, but generates TX traffic)
        memset(packet, 0, sizeof(packet));
        int packet_len = radiotap_len + 100;  // Rough size
        
        ssize_t sent = sendto(sockfd_tx, packet, packet_len, 0,
                             (struct sockaddr*)&socket_address,
                             sizeof(socket_address));
        
        if (sent > 0) {
            pthread_mutex_lock(&stats_mutex);
            total_tx_packets++;
            pthread_mutex_unlock(&stats_mutex);
        }
        
        nanosleep(&sleep_time, NULL);
    }
    
    printf("[TX Thread] Exiting\n");
    return NULL;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: sudo %s <interface>\n", argv[0]);
        return 1;
    }

    char *dev = argv[1];
    struct sock_fprog bpf = {FILTER_LENGTH, bpfcode};
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    printf("=================================================\n");
    printf("Test: RX + TX Threads (No Control Logic)\n");
    printf("=================================================\n");
    printf("Interface: %s\n", dev);
    printf("RX: BPF filtered, continuous recvfrom()\n");
    printf("TX: Dummy packets at 250Hz\n\n");
    
    sockfd_rx = create_raw_socket(dev, &bpf);
    if (sockfd_rx == -1) {
        return 1;
    }
    printf("✓ RX socket created\n");
    
    sockfd_tx = create_tx_socket(dev, &ifindex);
    if (sockfd_tx == -1) {
        close(sockfd_rx);
        return 1;
    }
    printf("✓ TX socket created\n\n");
    
    // Start threads
    pthread_t rx_thread, tx_thread;
    
    if (pthread_create(&rx_thread, NULL, rx_thread_func, NULL) != 0) {
        fprintf(stderr, "Failed to create RX thread\n");
        return 1;
    }
    
    if (pthread_create(&tx_thread, NULL, tx_thread_func, NULL) != 0) {
        fprintf(stderr, "Failed to create TX thread\n");
        return 1;
    }
    
    printf("✓ Threads started\n");
    printf("✓ Running test... (Ctrl+C to stop)\n\n");
    
    // Wait for threads
    pthread_join(rx_thread, NULL);
    pthread_join(tx_thread, NULL);
    
    printf("\n\n✅ Test complete\n");
    printf("Total RX: %lu\n", total_rx_packets);
    printf("Motor 1: %lu\n", motor1_packets);
    printf("Motor 2: %lu\n", motor2_packets);
    printf("Total TX: %lu\n", total_tx_packets);
    
    close(sockfd_rx);
    close(sockfd_tx);
    return 0;
}
