/*
 * ESP32 ESP-NOW Gateway
 * 
 * Receives ESP-NOW packets from multiple motor ESP32s and forwards them
 * to a computer via USB serial. Also receives commands from computer and
 * broadcasts them via ESP-NOW to the appropriate motor.
 * 
 * This gateway architecture allows the computer to communicate with multiple
 * motors without monitor mode or raw sockets, using simple serial communication.
 * 
 * Hardware: ESP32 DevKit
 * Connection: USB to Computer
 * 
 * Packet Format:
 * RX (Motor → Computer): [6-byte MAC][20-byte MotorState][1-byte newline]
 * TX (Computer → Motor): [6-byte MAC][24-byte MotorCommand][1-byte newline]
 */

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

// Serial baud rate (high speed for low latency)
#define SERIAL_BAUD 921600

// Statistics
struct {
    uint32_t packets_received = 0;
    uint32_t packets_forwarded = 0;
    uint32_t packets_sent = 0;
    uint32_t serial_errors = 0;
    uint32_t espnow_errors = 0;
} stats;

// Motor state structure (must match ESP32 motor firmware)
struct __attribute__((packed)) MotorState {
    uint8_t motor_id;       // 1 byte
    uint8_t padding1;       // 1 byte
    uint16_t seq_num;       // 2 bytes
    uint8_t padding2[4];    // 4 bytes
    uint32_t timestamp_us;  // 4 bytes
    float position;         // 4 bytes
    float velocity;         // 4 bytes
    float torque;           // 4 bytes
};  // Total: 24 bytes

// Command structure (must match computer format)
struct __attribute__((packed)) MotorCommand {
    uint8_t motor_id;       // 1 byte
    uint8_t padding1;       // 1 byte
    uint8_t padding2;       // 1 byte
    uint8_t padding3;       // 1 byte
    float position;         // 4 bytes
    float velocity;         // 4 bytes
    float torque;           // 4 bytes
    float timestamp;        // 4 bytes
    float reserved;         // 4 bytes
};  // Total: 24 bytes

// Known motor MAC addresses (update with your actual MACs)
uint8_t MOTOR1_MAC[6] = {0xA8, 0x42, 0xE3, 0xCA, 0x2D, 0xE4};
uint8_t MOTOR2_MAC[6] = {0xAC, 0x67, 0xB2, 0x2A, 0x7A, 0x40};

// Peer info for sending commands
esp_now_peer_info_t motor1_peer;
esp_now_peer_info_t motor2_peer;

// Forward declarations
void printStats();

// ESP-NOW receive callback - forwards packets to computer via serial
void OnDataRecv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    stats.packets_received++;
    
    // Get source MAC address
    const uint8_t *mac = recv_info->src_addr;
    
    // Forward packet to computer via serial
    // Format: [6-byte MAC][N-byte data][newline]
    Serial.write(mac, 6);           // Source MAC
    Serial.write(data, len);         // Motor state data
    Serial.write('\n');              // Delimiter
    
    stats.packets_forwarded++;
    
    // Debug: Print first few packets
    static int debug_count = 0;
    if (debug_count < 5) {
        Serial.printf("[Gateway] RX from %02X:%02X:%02X:%02X:%02X:%02X, len=%d, forwarded\n",
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], len);
        debug_count++;
    }
}

// ESP-NOW send callback - track transmission success
void OnDataSent(const uint8_t *mac, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS) {
        stats.packets_sent++;
    } else {
        stats.espnow_errors++;
    }
}

void setup() {
    // Initialize serial at high speed
    Serial.begin(SERIAL_BAUD);
    while (!Serial) { delay(10); }
    
    Serial.println("\n========================================");
    Serial.println("ESP32 ESP-NOW Gateway");
    Serial.println("========================================");
    Serial.printf("Serial Baud: %d\n", SERIAL_BAUD);
    Serial.println("Mode: Motor RX → Serial TX, Serial RX → Motor TX");
    Serial.println("========================================\n");
    
    // Set device as a Wi-Fi Station
    WiFi.mode(WIFI_STA);
    
    // Print MAC address
    Serial.print("Gateway MAC: ");
    Serial.println(WiFi.macAddress());
    
    // Initialize ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("ERROR: ESP-NOW init failed!");
        return;
    }
    
    Serial.println("✅ ESP-NOW initialized");
    
    // Register callbacks
    esp_now_register_recv_cb(OnDataRecv);
    esp_now_register_send_cb(OnDataSent);
    
    // Add motor peers for sending commands
    // Motor 1
    memset(&motor1_peer, 0, sizeof(motor1_peer));
    memcpy(motor1_peer.peer_addr, MOTOR1_MAC, 6);
    motor1_peer.channel = 0;
    motor1_peer.encrypt = false;
    
    if (esp_now_add_peer(&motor1_peer) != ESP_OK) {
        Serial.println("ERROR: Failed to add Motor 1 peer");
    } else {
        Serial.printf("✅ Motor 1 peer added: %02X:%02X:%02X:%02X:%02X:%02X\n",
                     MOTOR1_MAC[0], MOTOR1_MAC[1], MOTOR1_MAC[2],
                     MOTOR1_MAC[3], MOTOR1_MAC[4], MOTOR1_MAC[5]);
    }
    
    // Motor 2
    memset(&motor2_peer, 0, sizeof(motor2_peer));
    memcpy(motor2_peer.peer_addr, MOTOR2_MAC, 6);
    motor2_peer.channel = 0;
    motor2_peer.encrypt = false;
    
    if (esp_now_add_peer(&motor2_peer) != ESP_OK) {
        Serial.println("ERROR: Failed to add Motor 2 peer");
    } else {
        Serial.printf("✅ Motor 2 peer added: %02X:%02X:%02X:%02X:%02X:%02X\n",
                     MOTOR2_MAC[0], MOTOR2_MAC[1], MOTOR2_MAC[2],
                     MOTOR2_MAC[3], MOTOR2_MAC[4], MOTOR2_MAC[5]);
    }
    
    Serial.println("\n✅ Gateway ready!");
    Serial.println("Waiting for packets...\n");
}

// Buffer for receiving commands from computer
uint8_t serial_buffer[256];
int serial_buffer_pos = 0;

void loop() {
    // Read commands from computer via serial
    // Format: [6-byte MAC][24-byte command][newline]
    while (Serial.available() > 0) {
        uint8_t byte = Serial.read();
        
        // Look for complete packet (6 + 24 + 1 = 31 bytes)
        if (byte == '\n') {
            // Check if we have a complete command packet
            if (serial_buffer_pos == 30) {  // 6 (MAC) + 24 (command)
                // Extract MAC and command
                uint8_t target_mac[6];
                memcpy(target_mac, serial_buffer, 6);
                
                MotorCommand cmd;
                memcpy(&cmd, serial_buffer + 6, 24);
                
                // Send command via ESP-NOW to target motor
                esp_err_t result = esp_now_send(target_mac, (uint8_t*)&cmd, sizeof(cmd));
                
                if (result == ESP_OK) {
                    stats.packets_sent++;
                    
                    // Debug: Print first few commands
                    static int cmd_debug = 0;
                    if (cmd_debug < 5) {
                        Serial.printf("[Gateway] TX to %02X:%02X:%02X:%02X:%02X:%02X, motor=%d, torque=%.3f\n",
                                     target_mac[0], target_mac[1], target_mac[2],
                                     target_mac[3], target_mac[4], target_mac[5],
                                     cmd.motor_id, cmd.torque);
                        cmd_debug++;
                    }
                } else {
                    stats.espnow_errors++;
                }
            } else {
                stats.serial_errors++;
            }
            
            // Reset buffer
            serial_buffer_pos = 0;
        } else {
            // Add byte to buffer
            if (serial_buffer_pos < sizeof(serial_buffer)) {
                serial_buffer[serial_buffer_pos++] = byte;
            } else {
                // Buffer overflow - reset
                serial_buffer_pos = 0;
                stats.serial_errors++;
            }
        }
    }
    
    // Print statistics every 5 seconds
    static unsigned long last_stats = 0;
    if (millis() - last_stats > 5000) {
        printStats();
        last_stats = millis();
    }
}

void printStats() {
    Serial.println("\n========== Gateway Statistics ==========");
    Serial.printf("RX from motors:    %u packets\n", stats.packets_received);
    Serial.printf("TX to computer:    %u packets\n", stats.packets_forwarded);
    Serial.printf("RX from computer:  N/A (in TX path)\n");
    Serial.printf("TX to motors:      %u packets\n", stats.packets_sent);
    Serial.printf("ESP-NOW errors:    %u\n", stats.espnow_errors);
    Serial.printf("Serial errors:     %u\n", stats.serial_errors);
    Serial.printf("Uptime:            %.1f seconds\n", millis() / 1000.0);
    Serial.println("========================================\n");
}
