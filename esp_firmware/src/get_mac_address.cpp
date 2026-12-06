#include <Arduino.h>
#include <WiFi.h>
#include <esp_system.h>

void printMacAddress() {
  Serial.println();
  Serial.println("=============================================");
  Serial.println("=== XIAO ESP32-C3 MAC Address Tool ===");
  Serial.println("=============================================");
  Serial.println();
  
  // Get and print MAC address
  String macAddress = WiFi.macAddress();
  Serial.print("MAC Address (String): ");
  Serial.println(macAddress);
  Serial.println();
  
  // Also print in byte format for code
  uint8_t mac[6];
  WiFi.macAddress(mac);
  Serial.print("For code use: {");
  for(int i = 0; i < 6; i++) {
    Serial.print("0x");
    if(mac[i] < 16) Serial.print("0");
    Serial.print(mac[i], HEX);
    if(i < 5) Serial.print(", ");
  }
  Serial.println("}");
  
  Serial.println();
  Serial.println("=============================================");
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  delay(2000);  // Wait for serial to initialize
  
  // Set WiFi to station mode
  WiFi.mode(WIFI_STA);
  delay(100);
  
  // Print MAC address at startup
  printMacAddress();
  
  Serial.println("Commands:");
  Serial.println("  r - Restart/Reboot ESP32");
  Serial.println("  m - Print MAC address again");
  Serial.println();
}

void loop() {
  // Check for serial commands
  if (Serial.available()) {
    char cmd = Serial.read();
    
    switch(cmd) {
      case 'r':
      case 'R':
        Serial.println("Restarting ESP32...");
        delay(500);
        ESP.restart();  // Software restart
        break;
        
      case 'm':
      case 'M':
        printMacAddress();
        break;
        
      default:
        // Ignore other characters
        break;
    }
  }
  
  delay(100);
}
