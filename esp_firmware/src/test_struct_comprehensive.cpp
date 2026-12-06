/****************************************************************************************
* ESP32 Comprehensive Struct Debug Firmware - Sends 10 Unique Test Packets
* 
* This firmware sends 10 different MotorState packets, each with unique, easily
* identifiable values for EVERY field. This allows us to:
*   1. Confirm the exact byte offset and endianness of each field
*   2. Verify timestamp parsing
*   3. Validate float encoding (IEEE 754)
*   4. Map the complete struct layout
* 
* Test Packets:
*   Packet 0: motor_id=0x00, seq_num=0x1000, timestamp=1000000, pos=0.0, vel=0.0, torque=0.0
*   Packet 1: motor_id=0x11, seq_num=0x1111, timestamp=1111111, pos=1.1, vel=11.1, torque=111.1
*   Packet 2: motor_id=0x22, seq_num=0x2222, timestamp=2222222, pos=2.2, vel=22.2, torque=222.2
*   Packet 3: motor_id=0x33, seq_num=0x3333, timestamp=3333333, pos=3.3, vel=33.3, torque=333.3
*   Packet 4: motor_id=0x44, seq_num=0x4444, timestamp=4444444, pos=4.4, vel=44.4, torque=444.4
*   Packet 5: motor_id=0x55, seq_num=0x5555, timestamp=5555555, pos=5.5, vel=55.5, torque=555.5
*   Packet 6: motor_id=0x66, seq_num=0x6666, timestamp=6666666, pos=6.6, vel=66.6, torque=666.6
*   Packet 7: motor_id=0x77, seq_num=0x7777, timestamp=7777777, pos=7.7, vel=77.7, torque=777.7
*   Packet 8: motor_id=0x88, seq_num=0x8888, timestamp=8888888, pos=8.8, vel=88.8, torque=888.8
*   Packet 9: motor_id=0x99, seq_num=0x9999, timestamp=9999999, pos=9.9, vel=99.9, torque=999.9
*
* Usage:
*   1. Flash this to ONE ESP32
*   2. Run struct_debug_receiver on computer to capture all 10 packets
*   3. Analyze each packet to confirm field offsets and values
*   4. Update C struct definition to match the true layout
*****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>

// ESP-NOW BROADCAST mode
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
esp_now_peer_info_t peerInfo;

// Motor state struct - MUST MATCH ESP32 layout!
struct MotorState {
  uint8_t motor_id;
  uint16_t seq_num;
  uint8_t padding;
  uint32_t timestamp_us;
  float position;
  float velocity;
  float torque;
} __attribute__((packed));  // Force no padding

// Array of 10 test packets
MotorState testPackets[10];
int currentPacketIndex = 0;
int packetsSent = 0;

// Callback for sent data
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  Serial.print("Packet ");
  Serial.print(currentPacketIndex);
  Serial.print(" send status: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "✅ Success" : "❌ Failed");
}

void printPacketInfo(int index) {
  MotorState* pkt = &testPackets[index];
  
  Serial.printf("\n--- Packet %d ---\n", index);
  Serial.printf("motor_id:      0x%02X (%u)\n", pkt->motor_id, pkt->motor_id);
  Serial.printf("seq_num:       0x%04X (%u)\n", pkt->seq_num, pkt->seq_num);
  Serial.printf("padding:       0x%02X (%u)\n", pkt->padding, pkt->padding);
  Serial.printf("timestamp_us:  0x%08X (%u)\n", pkt->timestamp_us, pkt->timestamp_us);
  Serial.printf("position:      %.2f\n", pkt->position);
  Serial.printf("velocity:      %.2f\n", pkt->velocity);
  Serial.printf("torque:        %.2f\n", pkt->torque);
  
  // Print raw bytes
  Serial.print("Raw bytes: ");
  uint8_t* bytes = (uint8_t*)pkt;
  for (size_t i = 0; i < sizeof(MotorState); i++) {
    Serial.printf("%02X ", bytes[i]);
  }
  Serial.println();
}

void initializeTestPackets() {
  Serial.println("\n========================================");
  Serial.println("Initializing 10 Test Packets");
  Serial.println("========================================");
  
  // Packet 0
  testPackets[0].motor_id = 0x00;
  testPackets[0].seq_num = 0x1000;
  testPackets[0].padding = 0x00;
  testPackets[0].timestamp_us = 1000000;
  testPackets[0].position = 0.0f;
  testPackets[0].velocity = 0.0f;
  testPackets[0].torque = 0.0f;
  
  // Packet 1
  testPackets[1].motor_id = 0x11;
  testPackets[1].seq_num = 0x1111;
  testPackets[1].padding = 0x11;
  testPackets[1].timestamp_us = 1111111;
  testPackets[1].position = 1.1f;
  testPackets[1].velocity = 11.1f;
  testPackets[1].torque = 111.1f;
  
  // Packet 2
  testPackets[2].motor_id = 0x22;
  testPackets[2].seq_num = 0x2222;
  testPackets[2].padding = 0x22;
  testPackets[2].timestamp_us = 2222222;
  testPackets[2].position = 2.2f;
  testPackets[2].velocity = 22.2f;
  testPackets[2].torque = 222.2f;
  
  // Packet 3
  testPackets[3].motor_id = 0x33;
  testPackets[3].seq_num = 0x3333;
  testPackets[3].padding = 0x33;
  testPackets[3].timestamp_us = 3333333;
  testPackets[3].position = 3.3f;
  testPackets[3].velocity = 33.3f;
  testPackets[3].torque = 333.3f;
  
  // Packet 4
  testPackets[4].motor_id = 0x44;
  testPackets[4].seq_num = 0x4444;
  testPackets[4].padding = 0x44;
  testPackets[4].timestamp_us = 4444444;
  testPackets[4].position = 4.4f;
  testPackets[4].velocity = 44.4f;
  testPackets[4].torque = 444.4f;
  
  // Packet 5
  testPackets[5].motor_id = 0x55;
  testPackets[5].seq_num = 0x5555;
  testPackets[5].padding = 0x55;
  testPackets[5].timestamp_us = 5555555;
  testPackets[5].position = 5.5f;
  testPackets[5].velocity = 55.5f;
  testPackets[5].torque = 555.5f;
  
  // Packet 6
  testPackets[6].motor_id = 0x66;
  testPackets[6].seq_num = 0x6666;
  testPackets[6].padding = 0x66;
  testPackets[6].timestamp_us = 6666666;
  testPackets[6].position = 6.6f;
  testPackets[6].velocity = 66.6f;
  testPackets[6].torque = 666.6f;
  
  // Packet 7
  testPackets[7].motor_id = 0x77;
  testPackets[7].seq_num = 0x7777;
  testPackets[7].padding = 0x77;
  testPackets[7].timestamp_us = 7777777;
  testPackets[7].position = 7.7f;
  testPackets[7].velocity = 77.7f;
  testPackets[7].torque = 777.7f;
  
  // Packet 8
  testPackets[8].motor_id = 0x88;
  testPackets[8].seq_num = 0x8888;
  testPackets[8].padding = 0x88;
  testPackets[8].timestamp_us = 8888888;
  testPackets[8].position = 8.8f;
  testPackets[8].velocity = 88.8f;
  testPackets[8].torque = 888.8f;
  
  // Packet 9
  testPackets[9].motor_id = 0x99;
  testPackets[9].seq_num = 0x9999;
  testPackets[9].padding = 0x99;
  testPackets[9].timestamp_us = 9999999;
  testPackets[9].position = 9.9f;
  testPackets[9].velocity = 99.9f;
  testPackets[9].torque = 999.9f;
  
  // Print all packets
  for (int i = 0; i < 10; i++) {
    printPacketInfo(i);
  }
  
  Serial.printf("\nPacket size: %u bytes\n", sizeof(MotorState));
  Serial.println("========================================");
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n========================================");
  Serial.println("ESP32 Comprehensive Struct Debug");
  Serial.println("========================================");
  
  // Initialize WiFi in station mode
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  
  // Print MAC address
  uint8_t mac[6];
  esp_wifi_get_mac(WIFI_IF_STA, mac);
  Serial.printf("ESP32 MAC Address: %02X:%02X:%02X:%02X:%02X:%02X\n",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  
  // Initialize ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("❌ ESP-NOW init failed!");
    return;
  }
  Serial.println("✅ ESP-NOW initialized");
  
  // Register callbacks
  esp_now_register_send_cb(OnDataSent);
  
  // Register broadcast peer
  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;
  
  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("❌ Failed to add broadcast peer");
    return;
  }
  Serial.println("✅ Broadcast peer added");
  
  // Initialize test packets
  initializeTestPackets();
  
  Serial.println("\n========================================");
  Serial.println("Starting transmission...");
  Serial.println("Will send all 10 packets in sequence");
  Serial.println("Then repeat the cycle");
  Serial.println("========================================\n");
}

void loop() {
  // Send current packet
  esp_err_t result = esp_now_send(broadcastAddress, 
                                   (uint8_t *)&testPackets[currentPacketIndex], 
                                   sizeof(MotorState));
  
  if (result == ESP_OK) {
    Serial.printf("📤 Sent packet %d (motor_id=0x%02X, seq=0x%04X, ts=%u)\n",
                  currentPacketIndex,
                  testPackets[currentPacketIndex].motor_id,
                  testPackets[currentPacketIndex].seq_num,
                  testPackets[currentPacketIndex].timestamp_us);
    packetsSent++;
  } else {
    Serial.printf("❌ Send failed for packet %d: %d\n", currentPacketIndex, result);
  }
  
  // Move to next packet
  currentPacketIndex = (currentPacketIndex + 1) % 10;
  
  // Print progress
  if (currentPacketIndex == 0) {
    Serial.printf("\n✅ Completed cycle, total packets sent: %d\n\n", packetsSent);
  }
  
  delay(500);  // Send every 500ms
}
