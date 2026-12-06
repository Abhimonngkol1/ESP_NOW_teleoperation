/*
Florenc Caminade
Thomas FLayols
Etienne Arlaud

Receive raw 802.11 packet and filter ESP-NOW vendor specific action frame using BPF filters.
https://hackaday.io/project/161896
https://github.com/thomasfla/Linux-ESPNOW

Adapted from :
https://stackoverflow.com/questions/10824827/raw-sockets-communication-over-wifi-receiver-not-able-to-receive-packets

1/Find your wifi interface:
$ iwconfig

2/Setup your interface in monitor mode :
$ sudo ifconfig wlp5s0 down
$ sudo iwconfig wlp5s0 mode monitor
$ sudo ifconfig wlp5s0 up

3/Run this code as root

===============================================================================
ENHANCED VERSION with packet statistics for bilateral teleoperation debugging
===============================================================================
This version adds:
- Packet rate tracking over time
- Detection of rate degradation
- Statistics summary
- Per-second rate display
===============================================================================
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
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <linux/if_arp.h>
#include <arpa/inet.h>
#include <assert.h>
#include <linux/filter.h>
#include <time.h>
#include <signal.h>

#define PACKET_LENGTH 400 //Approximate
#define MYDATA 18         //0x12
#define MAX_PACKET_LEN 1000

// Statistics tracking
static uint64_t total_packets = 0;
static uint64_t total_bytes = 0;
static struct timespec start_time;
static volatile int running = 1;

// Packet rate tracking (per-second buckets)
#define MAX_HISTORY 300  // Track up to 5 minutes
static uint64_t packets_per_second[MAX_HISTORY];
static int history_count = 0;


/*our MAC address*/
//{0xF8, 0x1A, 0x67, 0xB7, 0xeB, 0x0B};

/*ESP8266 host MAC address*/
//{0x84,0xF3,0xEB,0x73,0x55,0x0D};

// Signal handler for clean exit
void signal_handler(int sig) {
    (void)sig;
    running = 0;
}

// Get current time in seconds
double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

//filter action frame packets
  //Equivalent for tcp dump :
    //type 0 subtype 0xd0 and wlan[24:4]=0x7f18fe34 and wlan[32]=221 and wlan[33:4]&0xffffff = 0x18fe34 and wlan[37]=0x4
//NB : There is no filter on source or destination addresses, so this code will 'receive' the action frames sent by this computer...
#define FILTER_LENGTH 20
static struct sock_filter bpfcode[FILTER_LENGTH] = {
  { 0x30, 0, 0, 0x00000003 },	// ldb [3]	// radiotap header length : MS byte
  { 0x64, 0, 0, 0x00000008 },	// lsh #8	// left shift it
  { 0x7, 0, 0, 0x00000000 },	// tax		// 'store' it in X register
  { 0x30, 0, 0, 0x00000002 },	// ldb [2]	// radiotap header length : LS byte
  { 0x4c, 0, 0, 0x00000000 },	// or  x	// combine A & X to get radiotap header length in A
  { 0x7, 0, 0, 0x00000000 },	// tax		// 'store' it in X
  { 0x50, 0, 0, 0x00000000 },	// ldb [x + 0]		// right after radiotap header is the type and subtype
  { 0x54, 0, 0, 0x000000fc },	// and #0xfc		// mask the interesting bits, a.k.a 0b1111 1100
  { 0x15, 0, 10, 0x000000d0 },	// jeq #0xd0 jt 9 jf 19	// compare the types (0) and subtypes (0xd)
  { 0x40, 0, 0, 0x00000018 },	// Ld  [x + 24]			// 24 bytes after radiotap header is the end of MAC header, so it is category and OUI (for action frame layer)
  { 0x15, 0, 8, 0x7f18fe34 },	// jeq #0x7f18fe34 jt 11 jf 19	// Compare with category = 127 (Vendor specific) and OUI 18:fe:34
  { 0x50, 0, 0, 0x00000020 },	// ldb [x + 32]				// Begining of Vendor specific content + 4 ?random? bytes : element id
  { 0x15, 0, 6, 0x000000dd },	// jeq #0xdd jt 13 jf 19		// element id should be 221 (according to the doc)
  { 0x40, 0, 0, 0x00000021 },	// Ld  [x + 33]				// OUI (again!) on 3 LS bytes
  { 0x54, 0, 0, 0x00ffffff },	// and #0xffffff			// Mask the 3 LS bytes
  { 0x15, 0, 3, 0x0018fe34 },	// jeq #0x18fe34 jt 16 jf 19		// Compare with OUI 18:fe:34
  { 0x50, 0, 0, 0x00000025 },	// ldb [x + 37]				// Type
  { 0x15, 0, 1, 0x00000004 },	// jeq #0x4 jt 18 jf 19			// Compare type with type 0x4 (corresponding to ESP_NOW)
  { 0x6, 0, 0, 0x00040000 },	// ret #262144	// return 'True'
  { 0x6, 0, 0, 0x00000000 },	// ret #0	// return 'False'
};

void print_packet(uint8_t *data, int len)
{
    printf("----------------------------new packet-----------------------------------\n");
    int i;
    for (i = 0; i < len; i++)
    {
        if (i % 16 == 0)
            printf("\n");
        printf("0x%02x, ", data[i]);
    }
    printf("\n\n");
}

// Print detailed statistics
void print_statistics() {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    double elapsed = (now.tv_sec - start_time.tv_sec) + (now.tv_nsec - start_time.tv_nsec) / 1e9;
    
    printf("\n========================================\n");
    printf("📊 PACKET STATISTICS\n");
    printf("========================================\n");
    printf("Total packets:   %lu\n", total_packets);
    printf("Total bytes:     %lu\n", total_bytes);
    printf("Time elapsed:    %.2f seconds\n", elapsed);
    printf("Average rate:    %.2f pkt/s\n", total_packets / elapsed);
    printf("Average size:    %.1f bytes/packet\n", (double)total_bytes / total_packets);
    
    // Calculate statistics over time
    if (history_count > 0) {
        uint64_t min_rate = packets_per_second[0];
        uint64_t max_rate = packets_per_second[0];
        uint64_t sum = 0;
        
        for (int i = 0; i < history_count; i++) {
            if (packets_per_second[i] < min_rate) min_rate = packets_per_second[i];
            if (packets_per_second[i] > max_rate) max_rate = packets_per_second[i];
            sum += packets_per_second[i];
        }
        
        printf("\n📈 Rate Analysis:\n");
        printf("  Min rate:      %lu pkt/s\n", min_rate);
        printf("  Max rate:      %lu pkt/s\n", max_rate);
        printf("  Avg rate:      %.2f pkt/s\n", (double)sum / history_count);
        
        // Check for dropoff
        if (history_count >= 3) {
            uint64_t first_sec = packets_per_second[0];
            uint64_t recent_avg = 0;
            int recent_count = (history_count < 3) ? history_count : 3;
            for (int i = history_count - recent_count; i < history_count; i++) {
                recent_avg += packets_per_second[i];
            }
            recent_avg /= recent_count;
            
            if (recent_avg < first_sec * 0.5) {
                printf("\n⚠️  WARNING: Packet rate dropped significantly!\n");
                printf("   First second: %lu pkt/s\n", first_sec);
                printf("   Recent avg:   %lu pkt/s (%.1f%% of initial)\n", 
                       recent_avg, (double)recent_avg * 100.0 / first_sec);
                printf("   This suggests a SYSTEM CAPABILITY issue, not a code issue!\n");
                printf("   Possible causes:\n");
                printf("   - WiFi interference or congestion\n");
                printf("   - WiFi dongle overheating or throttling\n");
                printf("   - System resource exhaustion (CPU/memory)\n");
                printf("   - ESP32 transmission issues\n");
            } else {
                printf("\n✅ Packet rate is STABLE - code is working correctly\n");
            }
        }
        
        // Show per-second breakdown for last 10 seconds
        printf("\n📊 Last 10 seconds breakdown:\n");
        int start_idx = (history_count > 10) ? (history_count - 10) : 0;
        for (int i = start_idx; i < history_count; i++) {
            printf("  Second %d: %lu packets\n", i + 1, packets_per_second[i]);
        }
    }
    
    printf("========================================\n");
}

int create_raw_socket(char *dev, struct sock_fprog *bpf)
{
    struct sockaddr_ll sll;
    struct ifreq ifr;
    int fd, ifi, rb, attach_filter;

    bzero(&sll, sizeof(sll));
    bzero(&ifr, sizeof(ifr));

    fd = socket(PF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    assert(fd != -1);

    strncpy((char *)ifr.ifr_name, dev, IFNAMSIZ);
    ifi = ioctl(fd, SIOCGIFINDEX, &ifr);
    assert(ifi != -1);

    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_family = PF_PACKET;
    sll.sll_ifindex = ifr.ifr_ifindex;
    sll.sll_pkttype = PACKET_OTHERHOST;

    rb = bind(fd, (struct sockaddr *)&sll, sizeof(sll));
    assert(rb != -1);

    attach_filter = setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, bpf, sizeof(*bpf));
    assert(attach_filter != -1);

    return fd;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: sudo %s <interface>\n", argv[0]);
        fprintf(stderr, "Example: sudo %s wlp1s0\n", argv[0]);
        fprintf(stderr, "\nMake sure interface is in monitor mode:\n");
        fprintf(stderr, "  sudo ifconfig wlp1s0 down\n");
        fprintf(stderr, "  sudo iwconfig wlp1s0 mode monitor\n");
        fprintf(stderr, "  sudo ifconfig wlp1s0 up\n");
        fprintf(stderr, "  sudo iwconfig wlp1s0 channel 1\n");
        return 1;
    }

    uint8_t buff[MAX_PACKET_LEN] = {0};
    int sock_fd;
    char *dev = argv[1];
    struct sock_fprog bpf = {FILTER_LENGTH, bpfcode};

    // Set up signal handler
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // Initialize timing
    clock_gettime(CLOCK_MONOTONIC, &start_time);
    memset(packets_per_second, 0, sizeof(packets_per_second));

    printf("========================================\n");
    printf("ESP-NOW Raw Packet Receiver\n");
    printf("(Original Linux-ESPNOW code with stats)\n");
    printf("========================================\n");
    printf("Interface: %s\n", dev);
    printf("Filter: ESP-NOW action frames only\n");
    printf("\n");

    sock_fd = create_raw_socket(dev, &bpf); /* Creating the raw socket */

    printf("✓ Raw socket created\n");
    printf("✓ BPF filter attached\n");
    printf("\nWaiting to receive ESP-NOW packets... (Ctrl+C to stop)\n\n");

    // Variables for tracking
    double last_print_time = get_time_seconds();
    uint64_t last_total = 0;
    uint64_t packets_this_second = 0;
    int last_second = 0;
    int print_detailed = 1;  // Print first 5 packets in detail

    while (running)
    {
        int len = recvfrom(sock_fd, buff, MAX_PACKET_LEN, MSG_TRUNC, NULL, 0);

        if (len < 0)
        {
            if (running) {
                perror("Socket receive failed or error");
            }
            break;
        }
        
        // Update statistics
        total_packets++;
        total_bytes += len;
        packets_this_second++;
        
        // Print first few packets in detail
        if (print_detailed && total_packets <= 5) {
            printf("\n📦 Packet #%lu (length: %d bytes)\n", total_packets, len);
            print_packet(buff, len);
            if (total_packets == 5) {
                printf("(Suppressing detailed packet dumps for performance...)\n\n");
                print_detailed = 0;
            }
        }
        
        // Check if we've moved to a new second
        double current_time = get_time_seconds();
        int second_index = (int)current_time;
        if (second_index != last_second) {
            // Store the packet count for the previous second
            if (history_count < MAX_HISTORY) {
                packets_per_second[history_count] = packets_this_second;
                history_count++;
            } else {
                // Shift history if we're full
                for (int i = 0; i < MAX_HISTORY - 1; i++) {
                    packets_per_second[i] = packets_per_second[i + 1];
                }
                packets_per_second[MAX_HISTORY - 1] = packets_this_second;
            }
            packets_this_second = 0;
            last_second = second_index;
        }
        
        // Print rate every second
        if (current_time - last_print_time >= 1.0) {
            uint64_t pkt_this_interval = total_packets - last_total;
            double interval = current_time - last_print_time;
            double elapsed_total = current_time - (start_time.tv_sec + start_time.tv_nsec / 1e9);
            
            printf("[%5.1fs] Total: %6lu pkts | This sec: %4lu pkts/s | Avg: %6.1f pkts/s | Bytes: %lu\n",
                   elapsed_total,
                   total_packets,
                   pkt_this_interval,
                   total_packets / elapsed_total,
                   total_bytes);
            
            last_print_time = current_time;
            last_total = total_packets;
        }
    }
    
    printf("\n\nShutting down...\n");
    close(sock_fd);
    
    print_statistics();
    
    printf("\nDone.\n");
    return 0;
}
