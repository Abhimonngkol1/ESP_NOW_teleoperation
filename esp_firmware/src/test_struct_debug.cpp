/****************************************************************************************
* ESP32 Test Firmware - Sends Known Packet for Struct Reverse Engineering
* 
* This firmware sends a MotorState packet with all fields set to easily identifiable
* values, allowing us to capture the raw bytes and determine the exact struct layout.
* 
* Expected values:
*   motor_id = 0xAA (170)
*   seq_num = 0xBBCC (48076)
*   padding = 0xDD (221)
*   timestamp_us = 0xEEEEEEEE (4008636142)
*   position = 1.5f
*   velocity = 2.5f
*   torque = 3.5f
*
* Usage:
*   1. Flash this to ONE ESP32
*   2. Run espnow_receiver on computer to capture raw bytes
*   3. Compare captured bytes with expected layout
*   4. Update C struct definition to match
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

MotorState testPacket;

// Callback for sent data
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  Serial.print("Packet send status: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "✅ Success" : "❌ Failed");
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n========================================");
  Serial.println("ESP32 Struct Debug Test Firmware");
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
  
  // Initialize test packet with known values
  testPacket.motor_id = 0xAA;           // 170 decimal
  testPacket.seq_num = 0xBBCC;          // 48076 decimal
  testPacket.padding = 0xDD;            // 221 decimal
  testPacket.timestamp_us = 0xEEEEEEEE; // 4008636142 decimal
  testPacket.position = 1.5f;           // IEEE 754: 0x3FC00000
  testPacket.velocity = 2.5f;           // IEEE 754: 0x40200000
  testPacket.torque = 3.5f;             // IEEE 754: 0x40600000
  
  Serial.println("\n========================================");
  Serial.println("Test Packet Values:");
  Serial.println("========================================");
  Serial.printf("motor_id:      0x%02X (%u)\n", testPacket.motor_id, testPacket.motor_id);
  Serial.printf("seq_num:       0x%04X (%u)\n", testPacket.seq_num, testPacket.seq_num);
  Serial.printf("padding:       0x%02X (%u)\n", testPacket.padding, testPacket.padding);
  Serial.printf("timestamp_us:  0x%08X (%u)\n", testPacket.timestamp_us, testPacket.timestamp_us);
  Serial.printf("position:      %.2f (0x", testPacket.position);
  uint32_t pos_hex = *((uint32_t*)&testPacket.position);
  Serial.printf("%08X)\n", pos_hex);
  Serial.printf("velocity:      %.2f (0x", testPacket.velocity);
  uint32_t vel_hex = *((uint32_t*)&testPacket.velocity);
  Serial.printf("%08X)\n", vel_hex);
  Serial.printf("torque:        %.2f (0x", testPacket.torque);
  uint32_t torque_hex = *((uint32_t*)&testPacket.torque);
  Serial.printf("%08X)\n", torque_hex);
  Serial.printf("\nTotal packet size: %u bytes\n", sizeof(MotorState));
  
  // Print expected byte sequence
  Serial.println("\n========================================");
  Serial.println("Expected Raw Bytes (in order):");
  Serial.println("========================================");
  uint8_t* bytes = (uint8_t*)&testPacket;
  for (size_t i = 0; i < sizeof(MotorState); i++) {
    Serial.printf("Byte %2u: 0x%02X (%3u)\n", i, bytes[i], bytes[i]);
  }
  
  Serial.println("\n========================================");
  Serial.println("Sending test packet every 1 second...");
  Serial.println("========================================\n");
}

void loop() {
  // Send test packet
  esp_err_t result = esp_now_send(broadcastAddress, (uint8_t *)&testPacket, sizeof(testPacket));
  
  if (result == ESP_OK) {
    Serial.println("📤 Test packet sent");
  } else {
    Serial.printf("❌ Send failed: %d\n", result);
  }
  
  // Increment sequence number for next packet
  testPacket.seq_num++;
  
  delay(1000);  // Send once per second
}
