/*
 * ESP32 ESP-NOW Echo Test
 * Receives ESP-NOW packets and prints them to serial
 * Add this to your ESP32 to verify PC transmission is working
 */

#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>

// Your PC MAC address (from: ifconfig wlp1s0 | grep ether)
uint8_t pc_mac[] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};

void onDataRecv(const esp_now_recv_info_t * recv_info, const uint8_t *data, int len) {
    const uint8_t *mac = recv_info->src_addr;
    if (len < 1) return;
    Serial.println("========================================");
    Serial.println("✓ ESP-NOW PACKET RECEIVED FROM PC!");
    Serial.println("========================================");
    
    Serial.print("From MAC: ");
    for (int i = 0; i < 6; i++) {
        Serial.printf("%02X", mac[i]);
        if (i < 5) Serial.print(":");
    }
    Serial.println();
    
    Serial.printf("Length: %d bytes\n", len);
    
    Serial.print("Data (hex): ");
    for (int i = 0; i < len && i < 50; i++) {
        Serial.printf("%02X ", data[i]);
    }
    Serial.println();
    
    // If it looks like MotorCommand struct
    if (len >= 5) {
        uint8_t motor_id = data[0];
        float torque;
        memcpy(&torque, data + 1, sizeof(float));
        Serial.printf("Parsed as MotorCommand: motor_id=%d, torque=%.3f\n", 
                      motor_id, torque);
    }
    
    Serial.println("========================================\n");
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("\n\n=== ESP-NOW Echo Test ===");
    
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    
    // IMPORTANT: Set to channel 1 to match PC
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    
    Serial.print("ESP32 MAC: ");
    Serial.println(WiFi.macAddress());
    
    if (esp_now_init() != ESP_OK) {
        Serial.println("ERROR: ESP-NOW init failed!");
        return;
    }
    Serial.println("✓ ESP-NOW initialized");
    
    // Register PC as peer
    esp_now_peer_info_t peerInfo;
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, pc_mac, 6);
    peerInfo.channel = 1;
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("ERROR: Failed to add PC as peer!");
    } else {
        Serial.print("✓ Added PC as peer: ");
        for (int i = 0; i < 6; i++) {
            Serial.printf("%02X", pc_mac[i]);
            if (i < 5) Serial.print(":");
        }
        Serial.println();
    }
    
    // Register receive callback
    esp_now_register_recv_cb(onDataRecv);
    Serial.println("✓ Receive callback registered");
    
    Serial.println("\nWaiting for ESP-NOW packets from PC...");
    Serial.println("Run on PC: sudo ./test_espnow_tx wlp1s0 <THIS_ESP32_MAC>\n");
}

void loop() {
    // Just wait for packets
    delay(1000);
    Serial.print(".");
}
