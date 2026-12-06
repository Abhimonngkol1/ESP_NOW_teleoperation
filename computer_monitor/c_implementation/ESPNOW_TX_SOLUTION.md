# ESP-NOW Bidirectional Communication - SOLUTION

## 🎯 Problem Summary

The C implementation (`bilateral_teleop_full_c`) could **receive** ESP-NOW packets from ESP32 but could **not send** packets back to the ESP32. The Python implementation worked perfectly in both directions.

## 🔍 Root Cause

The original C sender was constructing **Ethernet frames** instead of **802.11 frames with radiotap headers**. When you send packets in WiFi monitor mode, you need to:

1. **Add a radiotap header** - tells the WiFi driver how to transmit
2. **Use 802.11 MAC frame format** - not Ethernet
3. **Wrap ESP-NOW data in Action Frame** - ESP-NOW uses vendor-specific action frames

## ✅ Solution

We adopted the **Linux-ESPNOW** approach (https://github.com/thomasfla/Linux-ESPNOW) which the Python implementation was already using via Scapy.

### Packet Structure

```
┌─────────────────────────────────────────────────────────────────┐
│ Radiotap Header (38 bytes)                                       │
│ - Tells WiFi driver: channel, rate, flags                        │
├─────────────────────────────────────────────────────────────────┤
│ 802.11 MAC Header (24 bytes)                                     │
│ - Frame Control: type=0, subtype=13 (action frame)              │
│ - Addresses: dst_mac, src_mac, bssid                            │
├─────────────────────────────────────────────────────────────────┤
│ Action Frame Body (15 bytes)                                     │
│ - Category: 0x7f (Vendor Specific)                              │
│ - OUI: 0x18fe34 (Espressif)                                     │
│ - Vendor data: 4 random bytes                                   │
├─────────────────────────────────────────────────────────────────┤
│ ESP-NOW Payload Element                                          │
│ - Element ID: 0xdd (Vendor Specific)                            │
│ - Length: 4 + payload_size                                      │
│ - OUI: 0x18fe34                                                 │
│ - Type: 0x04 (ESP-NOW data)                                     │
│ - YOUR DATA (e.g., MotorCommand struct)                         │
└─────────────────────────────────────────────────────────────────┘
```

## 📝 Code Changes

### Updated `send_motor_command()` in `bilateral_teleop_full_c.c`

```c
int send_motor_command(int sockfd, char *dev, uint8_t *dst_mac, MotorCommand *cmd) {
    uint8_t packet[MAX_PACKET_LEN];
    int packet_len = 0;
    
    // Get interface MAC
    struct ifreq ifr;
    strncpy(ifr.ifr_name, dev, IFNAMSIZ);
    ioctl(sockfd, SIOCGIFHWADDR, &ifr);
    uint8_t *src_mac = (uint8_t *)ifr.ifr_hwaddr.sa_data;
    
    // 1. Add Radiotap Header (38 bytes)
    uint8_t radiotap_header[] = {
        0x00, 0x00, 0x26, 0x00, 0x2f, 0x40, 0x00, 0xa0, 0x20, 0x08, 
        0x00, 0xa0, 0x20, 0x08, 0x00, 0x00, 0xdf, 0x32, 0xfe, 0x1f, 
        0x00, 0x00, 0x00, 0x00, 0x10, 0x0c, 0x6c, 0x09, 0xc0, 0x00, 
        0xd3, 0x00, 0x00, 0x00, 0xd3, 0x00, 0xc7, 0x01
    };
    memcpy(packet, radiotap_header, sizeof(radiotap_header));
    packet_len += sizeof(radiotap_header);
    
    // 2. Add 802.11 MAC Header (24 bytes)
    packet[packet_len++] = 0xd0;  // Frame Control
    packet[packet_len++] = 0x00;
    packet[packet_len++] = 0x3a;  // Duration
    packet[packet_len++] = 0x01;
    memcpy(packet + packet_len, dst_mac, 6); packet_len += 6;  // Addr1: dest
    memcpy(packet + packet_len, src_mac, 6); packet_len += 6;  // Addr2: src
    memcpy(packet + packet_len, src_mac, 6); packet_len += 6;  // Addr3: BSSID
    packet[packet_len++] = 0x70;  // Sequence Control
    packet[packet_len++] = 0x51;
    
    // 3. Add Action Frame Body
    packet[packet_len++] = 0x7f;        // Category: Vendor Specific
    packet[packet_len++] = 0x18;        // OUI: Espressif
    packet[packet_len++] = 0xfe;
    packet[packet_len++] = 0x34;
    packet[packet_len++] = 0xa2;        // Vendor data (4 random bytes)
    packet[packet_len++] = 0x03;
    packet[packet_len++] = 0x92;
    packet[packet_len++] = 0xb0;
    
    // 4. Add ESP-NOW Payload Element
    packet[packet_len++] = 0xdd;        // Element ID
    packet[packet_len++] = 4 + sizeof(MotorCommand);  // Length
    packet[packet_len++] = 0x18;        // OUI
    packet[packet_len++] = 0xfe;
    packet[packet_len++] = 0x34;
    packet[packet_len++] = 0x04;        // Type: ESP-NOW data
    
    // 5. Add your command data
    memcpy(packet + packet_len, cmd, sizeof(MotorCommand));
    packet_len += sizeof(MotorCommand);
    
    // 6. Pad to minimum size
    while (packet_len < 200) {
        packet[packet_len++] = 0x00;
    }
    
    // 7. Send it!
    return sendto(sockfd, packet, packet_len, 0, NULL, 0);
}
```

## 🧪 Testing

### Standalone Test Tool

We created `test_espnow_tx.c` - a minimal test that sends one ESP-NOW packet:

```bash
# Compile
gcc -o test_espnow_tx test_espnow_tx.c -O2 -Wall

# Run (replace with your ESP32 MAC)
sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4
```

### Bidirectional Test Script

Use `test_bidirectional.sh` to verify both RX and TX:

```bash
sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4
```

This will:
1. Listen for ESP32 packets (5 sec)
2. Send a test command to ESP32
3. Listen for ESP32 response (5 sec)

## 📋 Prerequisites

### 1. WiFi Monitor Mode

```bash
# Setup (only once per boot)
sudo ./prep.sh wlp1s0

# Verify
iwconfig wlp1s0
# Should show: Mode:Monitor
```

### 2. Channel Match

**CRITICAL**: Your PC and ESP32 **must** be on the same WiFi channel!

```bash
# Check current channel
iwconfig wlp1s0

# Change channel to match ESP32 (e.g., channel 1)
sudo iwconfig wlp1s0 channel 1
```

On ESP32:
```cpp
esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
```

### 3. ESP32 Peer Configuration

Your ESP32 must add your PC's MAC as a peer:

```cpp
// Get your PC MAC with: ifconfig wlp1s0 | grep ether
uint8_t pc_mac[6] = {0xXX, 0xXX, 0xXX, 0xXX, 0xXX, 0xXX};

esp_now_peer_info_t peerInfo;
memset(&peerInfo, 0, sizeof(peerInfo));
memcpy(peerInfo.peer_addr, pc_mac, 6);
peerInfo.channel = 1;  // Match your channel
peerInfo.encrypt = false;
esp_now_add_peer(&peerInfo);
```

## 🐛 Troubleshooting

### "Packets sent but ESP32 not receiving"

1. **Check channel match**:
   ```bash
   iwconfig wlp1s0  # Your PC
   # vs
   # ESP32 WiFi.channel() or esp_wifi_get_channel()
   ```

2. **Check ESP32 has your PC as peer**:
   ```cpp
   // ESP32: Print all peers
   esp_now_peer_num_t peerNum;
   esp_now_get_peer_num(&peerNum);
   Serial.printf("Peers: %d\n", peerNum.total_num);
   ```

3. **Check MAC address**:
   ```bash
   # Your PC
   ifconfig wlp1s0 | grep ether
   
   # Must match what you configured on ESP32
   ```

4. **Monitor with Wireshark**:
   ```bash
   sudo wireshark -i wlp1s0 -k -f "wlan addr1 A8:42:E3:CA:2D:E4"
   ```
   Look for Action frames with OUI 18:fe:34

### "No packets received from ESP32"

This is a **different** problem (RX, not TX). Check:

1. Monitor mode: `iwconfig wlp1s0`
2. BPF filter in code: should match ESP-NOW vendor OUI
3. ESP32 is transmitting: check serial output
4. Channel match

## 📚 References

- **Linux-ESPNOW**: https://github.com/thomasfla/Linux-ESPNOW
  - Working Python/C example we based our solution on
  
- **ESP-NOW Protocol**: 
  - Uses IEEE 802.11 Action Frames
  - Vendor-specific frames (OUI: 18:fe:34 = Espressif)
  - Element ID 0xdd (vendor-specific information element)

- **Radiotap**: http://www.radiotap.org/
  - Standard for injecting/capturing 802.11 frames
  - Allows specifying TX parameters (channel, rate, power)

## ✅ Verification

After implementing this solution:

```bash
# 1. Setup
sudo ./prep.sh wlp1s0

# 2. Match channel (example: channel 1)
sudo iwconfig wlp1s0 channel 1

# 3. Test RX (should see ESP32 packets)
sudo ./espnow_receiver wlp1s0

# 4. Test TX (should send successfully)
sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4

# 5. Full bidirectional test
sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4

# 6. Run full bilateral control
sudo ./bilateral_teleop_full_c wlp1s0
```

## 🎉 Result

With these changes, the C implementation now has **full bidirectional ESP-NOW communication**:
- ✅ Receives telemetry from ESP32 motors
- ✅ Sends torque commands back to ESP32 motors
- ✅ Implements full bilateral teleoperation control loop
- ✅ Matches Python implementation performance

The key was understanding that **WiFi monitor mode transmission requires proper 802.11 frame formatting**, not Ethernet frames!
