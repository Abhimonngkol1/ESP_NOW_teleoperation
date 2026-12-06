//* BOARD 1 - SENDING BOARD */
// ESP32-WROOM-32:
  // COM3
  // MAC: a0:a3:b3:2c:57:54 
  // receiver: 0xA0, 0xA3, 0xB3, 0x2C, 0x5F, 0x44
// ESP32-WROOM-32U:
  // COM6
  // MAC: 30:ae:a4:96:7b:1c
  // receiver: 0xAC, 0x67, 0xB2, 0x2C, 0x18, 0xD4
  // broadcast: 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF

/* TICK TEST (success-rate-test) */
  // send packets at a specified rate (TICK) without sender callback 

//* BOARD 1 - SENDING BOARD */
// ESP32-WROOM-32:
  // COM3
  // MAC: a0:a3:b3:2c:57:54 
  // receiver: 0xA0, 0xA3, 0xB3, 0x2C, 0x5F, 0x44
// ESP32-WROOM-32U:
  // COM6
  // MAC: 30:ae:a4:96:7b:1c
  // receiver: 0xAC, 0x67, 0xB2, 0x2C, 0x18, 0xD4
  // broadcast: 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF

/* TICK TEST (success-rate-test) */
  // send packets at a specified rate (TICK) without sender callback 

  #include <Arduino.h>
  #include <esp_now.h>
  #include <WiFi.h>
  #include <esp_timer.h>
  #include "esp_private/wifi.h"
  #include <WiFi.h>
  
  #define SIZE 5005
  #define PERIOD 5000000 
  #define DELAY 5000000 // 5 seconds - delay for other board to set up as well
  #define TICK 1000
  
  // RECEIVER MAC Address
  uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};;
  
  // create structs to hold send and receive results
  struct sendResults {
    int error;
    unsigned long timestamp;
    unsigned long timestamp_result;
    int data;
  };
  
  // create array of structs to hold send and receive results
  struct sendResults sendResultsArray[SIZE];
  
  // initialise counters to track position in array
  int sendCounter = -1;
  int dataCounter = 0;
  
  // initialise struct arrays with 0 values
  void initialiseArrays() {
    for (int i = 0; i < SIZE; i++) {
      sendResultsArray[i].timestamp = -1;
      sendResultsArray[i].timestamp_result = -1;
      sendResultsArray[i].error = -1;
      sendResultsArray[i].data = -1;
    }
  }
  
  // initialise time counters
  unsigned long send_start = 0; // time when first packet is sent
  unsigned long send_end = 0; // time when esp_now is de-init (for debugging)
  
  // initialise packet counters
  int send_attempted = 0; // number of attempted messages sent (based on loop)
  int send_successful_result = 0; // number of successful messages sent based on esp_now_send result
  int send_successful_clbk = 0; // number of successful messages sent based on callback function
  
  // initialise state variable for FSM
  int state = 0; 
  
  // Structure example to send data - must match the receiver structure
  typedef struct struct_message_send {
    int b;
    char myCharArray[244];
  } struct_message_send;
  
  // Create a struct_message_send called myData_send
  struct_message_send myData_send;
  
  // Create variable of type esp_now_peer_info_t to store info about the peer
  esp_now_peer_info_t peerInfo;
  
  // initialise timer
  hw_timer_t *Timer0_Cfg = NULL;
  
  // initialise timer ISR
  void IRAM_ATTR Timer0_ISR() {
    if (micros() < DELAY) {
      state = 0;
    } else if ((send_start == 0) && (micros() > DELAY)) { 
      send_start = micros(); 
      state = 1;
    } else if (micros() < (send_start + PERIOD)) { 
      dataCounter++;
      state = 1; 
    } else { 
      state = 2; 
    }
  }
  
  void setup() {
    // Initialize Serial Monitor
    Serial.begin(115200);
    // Set device as a Wi-Fi Station
    WiFi.mode(WIFI_STA);
    esp_wifi_set_channel(8, WIFI_SECOND_CHAN_NONE);
    // initialise arrays
    initialiseArrays();
  
    // initialise data for sending (to create packet of 248 bytes)
    strcpy(myData_send.myCharArray, "THIS IS A CHAR");
  
    // FIXED: Updated timer initialization for newer ESP32 Arduino Core
    Timer0_Cfg = timerBegin(1000000); // 1MHz frequency (1 microsecond resolution)
    timerAttachInterrupt(Timer0_Cfg, &Timer0_ISR);
    timerAlarm(Timer0_Cfg, TICK, true, 0); // TICK microseconds, auto-reload, unlimited
  
    // Init ESP-NOW
    if (esp_now_init() != ESP_OK) {
      Serial.println("Error initializing ESP-NOW");
    }
  
      // set WiFi data rate 
    if (esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M) != ESP_OK) {
      Serial.println("Error setting peer rate");
    }
  
    // pair with another ESP-NOW device to send data
    memcpy(peerInfo.peer_addr, broadcastAddress, 6);
    peerInfo.channel = 0;  
    peerInfo.encrypt = false;
    
    // Add peer        
    if (esp_now_add_peer(&peerInfo) != ESP_OK){
      Serial.println("Failed to add peer");
    }
  }
  
  void loop() {
    switch (state) {
      case 0: {
        // do nothing
        break;
      }
  
      case 1: {
        // randomise values to send and store results in sendResultsArray
        sendCounter++; 
        myData_send.b = dataCounter;
        sendResultsArray[sendCounter].data = myData_send.b;
  
        // send data via esp-now for specified time period
        sendResultsArray[sendCounter].timestamp = micros();
        esp_err_t result = esp_now_send(broadcastAddress, (uint8_t *) &myData_send, sizeof(myData_send));
        send_attempted++;
        if (result == ESP_OK) {
          send_successful_result++;
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 0;
        } else if (result == ESP_ERR_ESPNOW_NOT_INIT){
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 1;
        } else if (result == ESP_ERR_ESPNOW_ARG){
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 2;
        } else if (result == ESP_ERR_ESPNOW_INTERNAL){
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 3;
        } else if (result == ESP_ERR_ESPNOW_NO_MEM){
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 4;
        } else if (result == ESP_ERR_ESPNOW_NOT_FOUND){
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 5;
        } else if (result == ESP_ERR_ESPNOW_IF){
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 6;
        } else {
          sendResultsArray[sendCounter].timestamp_result = micros();
          sendResultsArray[sendCounter].error = 7;
        }
        
        state = 0;
        break;
      }
        
      case 2: {
        // FIXED: Updated timer stop function
        timerStop(Timer0_Cfg);
  
        // de-init ESP-NOW
        send_end = micros();
        if (esp_now_deinit() != ESP_OK) {
          Serial.println("Error deinitializing ESP-NOW");
        }
  
        // print stored data in arrays
        for (int i = 0; i <= sendCounter; i++) {
          Serial.print("Send result (time, time_result, time_clbk, status (clbk), error (result), data) ");
          Serial.print(i);
          Serial.print(": ");
          Serial.print(sendResultsArray[i].timestamp);
          Serial.print(", ");
          Serial.print(sendResultsArray[i].timestamp_result);
          Serial.print(", ");
          Serial.print(sendResultsArray[i].error);
          Serial.print(", ");
          Serial.println(sendResultsArray[i].data);
        }
  
        Serial.print("Skipped data: ");
        int k = 0;
        int j = 0;
        while (sendResultsArray[k].data != -1) { 
          if (sendResultsArray[k].data != j) {
            Serial.print(j);
            Serial.print(",");
          } else {
            k++;
          }
          j++;
        }
        Serial.println("");
        // print results for plotting
        Serial.println("Results for plotting: ");
        Serial.print("Time (x) axis: ");
        for (int i = 0; i < sendCounter; i++) {
          Serial.print(sendResultsArray[i].timestamp);
          Serial.print(",");
        }
        Serial.println("");
        Serial.print("Error (y) axis: ");
        for (int i = 0; i < sendCounter; i++) {
          Serial.print(sendResultsArray[i].error);
          Serial.print(",");
        }
  
        // print overall results
        Serial.println("");
        Serial.println("Overall results: ");
        Serial.print("Start of sending: ");
        Serial.println(send_start);
        Serial.print("End of sending: ");
        Serial.println(send_end);
        Serial.print("No. of attempted sends: ");
        Serial.println(send_attempted);
        Serial.print("No. of successful sends (based on result): ");
        Serial.println(send_successful_result);
        Serial.print("Success rate (based on result/NO_MEM occurrence): ");
        Serial.print(((float) send_successful_result / (float) send_attempted * 100));
        Serial.println("%");
  
        state = 0;
        break;
      }
    }
  }