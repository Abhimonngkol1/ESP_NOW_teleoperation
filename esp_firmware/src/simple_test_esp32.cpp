/*
 * Simple ESP-NOW Test - ESP32 Side
 * Just sends a simple counter every second to the monitor
 */

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_system.h>

// Computer MAC Address (monitor)
uint8_t computerAddress[] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1};

esp_now_peer_info_t peerInfo;

// Simple test packet
struct TestPacket {
    uint8_t esp_id;     // ESP32 ID (1 or 2)
    uint32_t counter;   // Packet counter
    uint32_t timestamp; // Timestamp
    char message[16];   // Simple message
} testPacket;

uint32_t packetCounter = 0;
uint32_t sentPackets = 0;
uint32_t sendErrors = 0;

// Send callback to track delivery status
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    Serial.printf("Send Status: %s (packet #%u)\n", 
                  status == ESP_NOW_SEND_SUCCESS ? "SUCCESS" : "FAIL", 
                  packetCounter);
}

// Receive callback for commands from monitor
void OnDataRecv(const esp_now_recv_info_t * esp_now_info, const uint8_t *incomingData, int len) {
    Serial.printf("Received %d bytes from monitor\n", len);
    if (len >= 4) {
        uint32_t response = *(uint32_t*)incomingData;
        Serial.printf("Monitor response: %u\n", response);
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("=== ESP-NOW Simple Test ===");
    
    // Set device as Wi-Fi Station
    WiFi.mode(WIFI_STA);
    Serial.printf("ESP32 MAC: %s\n", WiFi.macAddress().c_str());

    // Init ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("ERROR: ESP-NOW init failed");
        return;
    }
    Serial.println("ESP-NOW initialized");

    // Set channel to 1
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
    Serial.println("WiFi channel set to 1");

    // Register callbacks
    esp_now_register_send_cb(OnDataSent);
    esp_now_register_recv_cb(OnDataRecv);

    // Add monitor as peer
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, computerAddress, 6);
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.channel = 1;
    peerInfo.encrypt = false;

    Serial.printf("Adding monitor peer: %02X:%02X:%02X:%02X:%02X:%02X\n",
                  computerAddress[0], computerAddress[1], computerAddress[2],
                  computerAddress[3], computerAddress[4], computerAddress[5]);

    esp_err_t addResult = esp_now_add_peer(&peerInfo);
    if (addResult != ESP_OK) {
        Serial.printf("ERROR: Failed to add peer! Code: 0x%x\n", addResult);
        return;
    }
    Serial.println("Peer added successfully!");

    // Initialize test packet
    testPacket.esp_id = 1;  // Change to 2 for second ESP32
    strcpy(testPacket.message, "Hello Monitor!");
    
    Serial.println("Starting test...");
}

void loop() {
    static unsigned long lastSend = 0;
    
    // Send packet every second
    if (millis() - lastSend >= 1000) {
        lastSend = millis();
        packetCounter++;
        
        testPacket.counter = packetCounter;
        testPacket.timestamp = millis();
        
        Serial.printf("Sending packet #%u...\n", packetCounter);
        
        esp_err_t result = esp_now_send(computerAddress, 
                                      (uint8_t*)&testPacket, 
                                      sizeof(testPacket));
        
        if (result == ESP_OK) {
            sentPackets++;
        } else {
            sendErrors++;
            Serial.printf("Send ERROR: 0x%x\n", result);
        }
        
        // Print stats every 10 packets
        if (packetCounter % 10 == 0) {
            Serial.printf("Stats: Sent=%u, Errors=%u, Success Rate=%.1f%%\n",
                         sentPackets, sendErrors, 
                         (sentPackets * 100.0f) / packetCounter);
        }
    }
    
    // Handle serial commands
    if (Serial.available()) {
        char cmd = Serial.read();
        switch(cmd) {
            case 's':
            case 'S':
                Serial.printf("Stats: Sent=%u, Errors=%u, Counter=%u\n",
                             sentPackets, sendErrors, packetCounter);
                break;
            case 'c':
            case 'C':
                packetCounter = 0;
                sentPackets = 0;
                sendErrors = 0;
                Serial.println("Counters reset");
                break;
            case 'r':
            case 'R':
                Serial.println("Rebooting ESP32...");
                delay(500);
                ESP.restart();
                break;
        }
    }
}
