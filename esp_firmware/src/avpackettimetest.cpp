#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_timer.h>

#define SIZE 1500
#define PERIOD 1000000 // 1 second (in microseconds)
#define DELAY 5000000 // 5 seconds - delay for other board to set up as well
#define TICK 900

// RECEIVER MAC Address
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// create structs to hold send and receive results
struct sendResults {
  int status;
  int error;
  unsigned long timestamp_attempt;
  unsigned long timestamp_sent;
  unsigned long timestamp_clbk;
  int data;
};

// create array of structs to hold send and receive results
struct sendResults sendResultsArray[SIZE];

// initialise counters to track position in array
int sendCounter = 0;
int dataCounter = 0;

// initialise struct arrays with 0 values
void initialiseArrays() {
  for (int i = 0; i < SIZE; i++) {
    sendResultsArray[i].timestamp_attempt = 0;
    sendResultsArray[i].timestamp_sent = 0;
    sendResultsArray[i].timestamp_clbk = 0;
    sendResultsArray[i].status = -1;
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

// initialise state variable for FSM and acknowledgement variable for callback
int state = 0; 
int ack = 0;

// Structure example to send data - must match the receiver structure
typedef struct struct_message_send {
  int b;
  char myCharArray[244];
} struct_message_send;

// Create a struct_message_send called myData_send
struct_message_send myData_send;

// Create variable of type esp_now_peer_info_t to store info about the peer
esp_now_peer_info_t peerInfo;

// callback function that will execute when data is sent
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  if (sendCounter < SIZE) {
    sendResultsArray[sendCounter].timestamp_clbk = micros();
    if (status == ESP_NOW_SEND_SUCCESS) {
      send_successful_clbk++;
      sendResultsArray[sendCounter].status = 1;
    } else {
      sendResultsArray[sendCounter].status = 0;
    }
  }
  ack = 1;
} 

void setup() {
  // Initialize Serial Monitor
  Serial.begin(115200);
  
  // Set device as a Wi-Fi Station
  WiFi.mode(WIFI_STA);

  // initialise arrays
  initialiseArrays();

  // initialise data for sending (to create packet of 248 bytes)
  strcpy(myData_send.myCharArray, "THIS IS A CHAR");

  // Init ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
  }

  // set WiFi data rate 
  if (esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M) != ESP_OK) {
    Serial.println("Error setting peer rate");
  }
  
  // Send CB to get the status of Transmitted packet
  esp_now_register_send_cb(OnDataSent); 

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
      if (micros() > DELAY) {
        state = 1; // start sending packet after delay
      }
      break;
    }

    case 1: {
      // send single packet
      myData_send.b = dataCounter;
      sendResultsArray[sendCounter].data = myData_send.b;
      dataCounter++;
      if (send_start == 0) {
        send_start = micros();
      }

      if (sendCounter < SIZE) {
        send_attempted++;
        sendResultsArray[sendCounter].timestamp_attempt = micros();      
        esp_err_t result = esp_now_send(broadcastAddress, (uint8_t *) &myData_send, sizeof(myData_send));

        if (result == ESP_OK) {
          sendResultsArray[sendCounter].timestamp_sent = micros();
          sendResultsArray[sendCounter].error = 0;
          send_successful_result++;
        } else {
          sendResultsArray[sendCounter].timestamp_sent = micros(); 
          sendResultsArray[sendCounter].error = 1;
        }
        state = 2;
      } else {
        send_end = micros();
        state = 3; // print results
      }

      break;
    }

    case 2: {
      // wait until acknowledgement is received
      if (ack == 1) {
        ack = 0;          
        if (sendResultsArray[sendCounter].status == 1) {
          sendCounter++; 
          state = 1; // continue sending packets
        } else {
          send_end = micros();
          state = 3; // print results
        }
      } else {
        state = 2;
      }

      break;
    }
      
    case 3: {
      // stop timer
      // timerAlarmDisable(Timer0_Cfg);

      // de-init ESP-NOW
      if (esp_now_deinit() != ESP_OK) {
        Serial.println("Error deinitializing ESP-NOW");
      }

      // calculate average, max and min send times (based on clbk - attempt)
      unsigned long sum = 0;
      unsigned long max = 0;
      unsigned long min = 100000000;
      for (int i = 0; i < sendCounter; i++) {
        unsigned long time = sendResultsArray[i].timestamp_clbk - sendResultsArray[i].timestamp_attempt;
        sum += time;
        if (time > max) {
          max = time;
        }
        if (time < min) {
          min = time;
        }
      }
      unsigned long avg = sum / (sendCounter + 1);

      // print stored data in arrays
      for (int i = 0; i < sendCounter; i++) {
        Serial.print("Send result (time_attempt, time_sent, time_clbk, status_clbk, error_result, data) ");
        Serial.print(i);
        Serial.print(": ");
        Serial.print(sendResultsArray[i].timestamp_attempt);
        Serial.print(", ");
        Serial.print(sendResultsArray[i].timestamp_sent);
        Serial.print(", ");
        Serial.print(sendResultsArray[i].timestamp_clbk);
        Serial.print(", ");
        Serial.print(sendResultsArray[i].status);
        Serial.print(", ");
        Serial.print(sendResultsArray[i].error);
        Serial.print(", ");
        Serial.println(sendResultsArray[i].data);
      }

      // print time results
      for (int i = 0; i < sendCounter; i++) {
        Serial.print("Times for send result (sent - attempt, clbk - sent, clbk - attempt) ");
        Serial.print(i);
        Serial.print(": ");
        Serial.print(sendResultsArray[i].timestamp_sent - sendResultsArray[i].timestamp_attempt);
        Serial.print(", ");
        Serial.print(sendResultsArray[i].timestamp_clbk - sendResultsArray[i].timestamp_sent);
        Serial.print(", ");
        Serial.println(sendResultsArray[i].timestamp_clbk - sendResultsArray[i].timestamp_attempt);
      }

      // print overall results
      Serial.print("Start of sending: ");
      Serial.println(send_start);
      Serial.print("End of sending: ");
      Serial.println(send_end);
      Serial.print("No. of attempted sends: ");
      Serial.println(send_attempted);
      Serial.print("No. of successful sends (based on result): ");
      Serial.println(send_successful_result);
      Serial.print("No. of successful sends (based on callback): ");
      Serial.println(send_successful_clbk);
      Serial.print("Success rate (based on result): ");
      Serial.print(((float) send_successful_result / (float) send_attempted * 100));
      Serial.println("%");
      Serial.print("Average send time (based on clbk - attempt) in microseconds: ");
      Serial.println(avg);
      Serial.print("Max send time (based on clbk - attempt) in microseconds: ");
      Serial.println(max);
      Serial.print("Min send time (based on clbk - attempt) in microseconds: ");
      Serial.println(min);

      state = 4; // do nothing
      break;
    }

    case 4: {
      // do nothing
      break;
    }
  }
} 