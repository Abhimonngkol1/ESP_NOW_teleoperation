/*
 * Minimal Bilateral Teleoperation (C) - Simplified, no extra diagnostics
 * - Same RX/TX setup as espnow_receiver
 * - No watchdog, no RTT, no Kalman, no disturbance observer
 * - Single control loop at 250 Hz
 * - Strict MAC whitelist routing
 *
 * Build: gcc -o bilateral_teleop_simple bilateral_teleop_simple.c -O2 -Wall -lm -lpthread
 * Run:  sudo ./bilateral_teleop_simple wlp1s0
 */

#define _POSIX_C_SOURCE 199309L
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <math.h>
#include <pthread.h>
#include <errno.h>

#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/filter.h>

#define MAX_PACKET_LEN 1000
#define CONTROL_LOOP_HZ 250

// Strict MAC whitelist
static uint8_t MOTOR1_MAC[6] = {0xA8,0x42,0xE3,0xCA,0x2D,0xE4};
static uint8_t MOTOR2_MAC[6] = {0xAC,0x67,0xB2,0x2A,0x7A,0x40};
static uint8_t PC_WIFI_MAC[6] = {0x1C,0xBF,0xCE,0x58,0x2E,0xB1};

#define FILTER_LENGTH 20
static struct sock_filter bpfcode[FILTER_LENGTH] = {
    { 0x30,0,0,0x00000003},{0x64,0,0,0x00000008},{0x7,0,0,0x00000000},{0x30,0,0,0x00000002},
    { 0x4c,0,0,0x00000000},{0x7,0,0,0x00000000},{0x50,0,0,0x00000000},{0x54,0,0,0x000000fc},
    { 0x15,0,10,0x000000d0},{0x40,0,0,0x00000018},{0x15,0,8,0x7f18fe34},{0x50,0,0,0x00000020},
    { 0x15,0,6,0x000000dd},{0x40,0,0,0x00000021},{0x54,0,0,0x00ffffff},{0x15,0,3,0x0018fe34},
    { 0x50,0,0,0x00000025},{0x15,0,1,0x00000004},{0x6,0,0,0x00040000},{0x6,0,0,0x00000000},
};

typedef struct __attribute__((packed)) {
    uint8_t motor_id; uint8_t pad1; uint16_t seq_num; uint8_t pad2[4];
    uint32_t timestamp_us; float position; float velocity; float torque;
} MotorState;

typedef struct __attribute__((packed)) {
    uint8_t motor_id; uint8_t pad1; uint8_t pad2; uint8_t pad3;
    float position; float velocity; float torque; float timestamp; float reserved;
} MotorCommand;

static volatile int running = 1;
static int sockfd = -1;
static int tx_sockfd = -1;

typedef struct {
    MotorState state;
    uint8_t src_mac[6];
    int fresh;
} MotorData;

static MotorData m1, m2;

static inline double get_time_seconds(){ struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); return ts.tv_sec + ts.tv_nsec/1e9; }
static inline uint64_t get_time_us(){ struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); return (uint64_t)ts.tv_sec*1000000ULL + (uint64_t)(ts.tv_nsec/1000); }

static inline int mac_equals(const uint8_t*a,const uint8_t*b){ return memcmp(a,b,6)==0; }
static inline void extract_mac(uint8_t*packet,int radiotap_len,uint8_t*mac){ memcpy(mac, packet + radiotap_len + 10, 6); }

static int parse_espnow_data(uint8_t *packet,int len,MotorState *state,uint8_t *src_mac){
    int radiotap_len = packet[2] | (packet[3] << 8);
    if (radiotap_len <= 0 || radiotap_len > len - 50) return -1;
    extract_mac(packet, radiotap_len, src_mac);
    int data_offset = radiotap_len + 24 + 4 + 1 + 1 + 3 + 1 + 4;
    if (data_offset + (int)sizeof(MotorState) > len) return -2;
    memcpy(state, packet + data_offset, sizeof(MotorState));
    return 0;
}

static int create_raw_socket(char *dev, struct sock_fprog *bpf){
    struct sockaddr_ll sll; struct ifreq ifr; int fd;
    memset(&sll,0,sizeof(sll)); memset(&ifr,0,sizeof(ifr));
    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL)); if (fd==-1){ perror("socket"); return -1; }
    strncpy(ifr.ifr_name, dev, IFNAMSIZ);
    if (ioctl(fd, SIOCGIFINDEX, &ifr) == -1){ perror("ioctl index"); close(fd); return -1; }
    sll.sll_protocol = htons(ETH_P_ALL); sll.sll_family = PF_PACKET; sll.sll_ifindex = ifr.ifr_ifindex; sll.sll_pkttype = PACKET_OTHERHOST;
    if (bind(fd, (struct sockaddr*)&sll, sizeof(sll)) == -1){ perror("bind"); close(fd); return -1; }
    // Modest buffer to avoid kernel drops, but not too large
    int bufsize = 2*1024*1024; setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize));
    if (setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf)) == -1){ perror("attach bpf"); close(fd); return -1; }
    return fd;
}

static int create_tx_socket(char *dev){
    struct sockaddr_ll sll; struct ifreq ifr; int fd;
    memset(&sll,0,sizeof(sll)); memset(&ifr,0,sizeof(ifr));
    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL)); if (fd==-1){ perror("tx socket"); return -1; }
    strncpy(ifr.ifr_name, dev, IFNAMSIZ);
    if (ioctl(fd, SIOCGIFINDEX, &ifr) == -1){ perror("ioctl index tx"); close(fd); return -1; }
    sll.sll_protocol = htons(ETH_P_ALL); sll.sll_family = PF_PACKET; sll.sll_ifindex = ifr.ifr_ifindex; sll.sll_pkttype = PACKET_HOST;
    if (bind(fd, (struct sockaddr*)&sll, sizeof(sll)) == -1){ perror("bind tx"); close(fd); return -1; }
    return fd;
}

static int send_motor_command(int tx_sockfd, char *dev, uint8_t *dst_mac, MotorCommand *cmd){
    uint8_t packet[MAX_PACKET_LEN]; int packet_len = 0; struct ifreq ifr;
    strncpy(ifr.ifr_name, dev, IFNAMSIZ);
    if (ioctl(tx_sockfd, SIOCGIFHWADDR, &ifr) == -1) return -1;
    uint8_t *src_mac = (uint8_t*)ifr.ifr_hwaddr.sa_data;
    uint8_t radiotap_header[] = {0x00,0x00,0x26,0x00,0x2f,0x40,0x00,0xa0,0x20,0x08,0x00,0xa0,0x20,0x08,0x00,0x00,0xdf,0x32,0xfe,0x1f,0x00,0x00,0x00,0x00,0x10,0x0c,0x6c,0x09,0xc0,0x00,0xd3,0x00,0x00,0x00,0xd3,0x00,0xc7,0x01};
    memcpy(packet, radiotap_header, sizeof(radiotap_header)); packet_len += sizeof(radiotap_header);
    packet[packet_len++]=0xd0; packet[packet_len++]=0x00; packet[packet_len++]=0x3a; packet[packet_len++]=0x01;
    memcpy(packet+packet_len, dst_mac, 6); packet_len+=6;
    memcpy(packet+packet_len, src_mac, 6); packet_len+=6;
    uint8_t bssid[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}; memcpy(packet+packet_len, bssid, 6); packet_len+=6;
    packet[packet_len++]=0x70; packet[packet_len++]=0x51;
    packet[packet_len++]=0x7f; packet[packet_len++]=0x18; packet[packet_len++]=0xfe; packet[packet_len++]=0x34;
    packet[packet_len++]=0xa2; packet[packet_len++]=0x03; packet[packet_len++]=0x92; packet[packet_len++]=0xb0;
    packet[packet_len++]=0xdd; packet[packet_len++]=5 + sizeof(MotorCommand);
    packet[packet_len++]=0x18; packet[packet_len++]=0xfe; packet[packet_len++]=0x34; packet[packet_len++]=0x04; packet[packet_len++]=0x01;
    memcpy(packet+packet_len, cmd, sizeof(MotorCommand)); packet_len += sizeof(MotorCommand);
    while (packet_len < 200 && packet_len < MAX_PACKET_LEN) packet[packet_len++]=0x00;
    return (sendto(tx_sockfd, packet, packet_len, 0, NULL, 0) < 0) ? -1 : 0;
}

static void *rx_thread(void *arg){ (void)arg;
    uint8_t buffer[MAX_PACKET_LEN]; MotorState state; uint8_t src_mac[6];
    printf("[RX] Started\n");
    while (running){
        ssize_t len = recvfrom(sockfd, buffer, MAX_PACKET_LEN, 0, NULL, NULL);
        if (len <= 0){ if (errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK) continue; perror("recvfrom"); break; }
        if (len < 50) continue;
        int radiotap_len = buffer[2] | (buffer[3]<<8);
        if (radiotap_len > 0 && radiotap_len < len - 50){
            uint8_t quick_src_mac[6]; extract_mac(buffer, radiotap_len, quick_src_mac);
            if (mac_equals(quick_src_mac, PC_WIFI_MAC)) continue; // ignore self TX
        }
        if (parse_espnow_data(buffer, len, &state, src_mac) != 0) continue;
        if (mac_equals(src_mac, MOTOR1_MAC)){ m1.state = state; memcpy(m1.src_mac, src_mac, 6); m1.fresh = 1; }
        else if (mac_equals(src_mac, MOTOR2_MAC)){ m2.state = state; memcpy(m2.src_mac, src_mac, 6); m2.fresh = 1; }
        // minimal periodic print
        static int count=0; if (++count % 500 == 0) printf("[RX] %d packets\n", count);
    }
    printf("[RX] Stopped\n"); return NULL; }

static void *control_thread(void *arg){ char *dev = (char*)arg;
    struct timespec interval = {0, (long)(1000000000LL/CONTROL_LOOP_HZ)};
    struct timespec next; clock_gettime(CLOCK_MONOTONIC, &next);
    printf("[CTRL] Started %d Hz\n", CONTROL_LOOP_HZ);
    while (running){
        // if both fresh, simple impedance-like control
        if (m1.fresh && m2.fresh){
            double pos_err_1 = m2.state.position - m1.state.position;
            double vel_err_1 = m2.state.velocity - m1.state.velocity;
            double pos_err_2 = -pos_err_1; // symmetric
            double vel_err_2 = -vel_err_1;
            double kp=8.0, kd=0.5, clamp=2.0;
            double torque1 = kp*pos_err_1 + kd*vel_err_1; if (torque1>clamp) torque1=clamp; if (torque1<-clamp) torque1=-clamp;
            double torque2 = kp*pos_err_2 + kd*vel_err_2; if (torque2>clamp) torque2=clamp; if (torque2<-clamp) torque2=-clamp;
            MotorCommand c1 = {1,0,0,0,(float)m1.state.position,(float)m1.state.velocity,(float)torque1,(float)get_time_us(),0.0f};
            MotorCommand c2 = {2,0,0,0,(float)m2.state.position,(float)m2.state.velocity,(float)torque2,(float)get_time_us(),0.0f};
            send_motor_command(tx_sockfd, dev, MOTOR1_MAC, &c1);
            send_motor_command(tx_sockfd, dev, MOTOR2_MAC, &c2);
            m1.fresh = 0; m2.fresh = 0;
        }
        // sleep to next
        next.tv_nsec += interval.tv_nsec; if (next.tv_nsec >= 1000000000LL){ next.tv_sec++; next.tv_nsec -= 1000000000LL; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    printf("[CTRL] Stopped\n"); return NULL; }

static void handle_signal(int sig){ (void)sig; running = 0; }

int main(int argc, char **argv){ if (argc<2){ fprintf(stderr, "Usage: %s <iface>\n", argv[0]); return 1; }
    char *iface = argv[1];
    printf("Minimal Bilateral Teleop (C)\nInterface: %s\n", iface);
    struct sock_fprog bpf = { .len = FILTER_LENGTH, .filter = bpfcode };
    sockfd = create_raw_socket(iface, &bpf); if (sockfd<0){ fprintf(stderr, "RX socket failed\n"); return 1; }
    tx_sockfd = create_tx_socket(iface); if (tx_sockfd<0){ fprintf(stderr, "TX socket failed\n"); close(sockfd); return 1; }
    pthread_t rx, ctrl; if (pthread_create(&rx,NULL,rx_thread,NULL)!=0){ perror("pthread_create rx"); return 1; }
    if (pthread_create(&ctrl,NULL,control_thread,iface)!=0){ perror("pthread_create ctrl"); running=0; pthread_join(rx,NULL); return 1; }
    signal(SIGINT, handle_signal); signal(SIGTERM, handle_signal);
    pthread_join(rx,NULL); pthread_join(ctrl,NULL);
    close(sockfd); close(tx_sockfd);
    printf("Shutdown complete\n"); return 0; }
