/****************************************************************************************
* Simplified bilateral teleoperation stepper motor controller for ESP32
* Reads motor state, sends to computer, receives torque commands from computer
*****************************************************************************************/

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <AccelStepper.h>

// Stepper motor pins (adjust according to your driver)
#define STEP_PIN 25
#define DIR_PIN 26
#define ENABLE_PIN 27

// Define Enable/Disable buttons
#define ENABLE_BUTTON 17
#define DISABLE_BUTTON 16

// COMPUTER MAC Address (the monitor/laptop)
uint8_t computerAddress[] = {0x1C, 0xBF, 0xCE, 0x58, 0x2E, 0xB1}; // Replace with your computer's actual MAC address

// Peer info for ESP-NOW
esp_now_peer_info_t peerInfo;

// Create stepper motor instance
AccelStepper stepper(AccelStepper::DRIVER, STEP_PIN, DIR_PIN);

// Motor control variables
int state = 1;
bool enabled = false;
bool readyToMove = false;

// Stepper motor parameters
const float STEPS_PER_REV = 200.0f * 16.0f; // 200 steps * 16 microsteps (adjust for your driver)
const float MAX_SPEED = 2000.0f;           // steps/second
const float MAX_ACCELERATION = 1000.0f;    // steps/second^2
const float POSITION_TO_STEPS = STEPS_PER_REV / (2.0f * PI); // Convert radians to steps

// Current motor state
struct MotorState {
  uint8_t motor_id;
  float position;    // in radians
  float velocity;    // in rad/s
  float torque;      // simulated based on acceleration
} currentMotorState;

// Received command from computer
struct ComputerCommand {
    float position;    // target position in radians
    float velocity;    // target velocity in rad/s
    float torque;      // desired torque (converted to acceleration)
} receivedCommand;

// Variables for velocity calculation
long lastPosition = 0;
unsigned long lastTime = 0;
float currentVelocity = 0.0f;

// Callback to receive command from computer via ESP-NOW
void OnDataRecv(const esp_now_recv_info_t * esp_now_info, const uint8_t *incomingData, int len) {
  if (len == sizeof(ComputerCommand)) {
    memcpy(&receivedCommand, incomingData, sizeof(receivedCommand));
    readyToMove = true;
  }
}

// Convert steps to radians
float stepsToRadians(long steps) {
  return (steps / STEPS_PER_REV) * 2.0f * PI;
}

// Convert radians to steps
long radiansToSteps(float radians) {
  return (long)(radians * POSITION_TO_STEPS);
}

// Update motor state (position, velocity, torque estimate)
void updateMotorState() {
  unsigned long currentTime = millis();
  long currentPosition = stepper.currentPosition();
  
  // Calculate velocity (rad/s)
  if (currentTime != lastTime) {
    float deltaTime = (currentTime - lastTime) / 1000.0f; // Convert to seconds
    long deltaSteps = currentPosition - lastPosition;
    currentVelocity = stepsToRadians(deltaSteps) / deltaTime;
    
    lastPosition = currentPosition;
    lastTime = currentTime;
  }
  
  // Update motor state
  currentMotorState.motor_id = 1; // You can change this for multiple motors
  currentMotorState.position = stepsToRadians(currentPosition);
  currentMotorState.velocity = currentVelocity;
  
  // Estimate torque based on acceleration (simplified model)
  float targetSpeed = stepper.speed();
  currentMotorState.torque = (targetSpeed - currentVelocity * POSITION_TO_STEPS) * 0.01f;
}

void setup() {
  /* Start Serial */
  Serial.begin(115200);
  Serial.println("Stepper Motor Controller Starting...");
  
  /* Set device as Wi-Fi Station */
  WiFi.mode(WIFI_STA);
  
  /* Print ESP32 MAC Address */
  Serial.print("ESP32 MAC Address: ");
  Serial.println(WiFi.macAddress());

  /* Init ESP-NOW */
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error initializing ESP-NOW");
    return;
  }

  /* Set WiFi data rate for fast communication */
  if (esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_54M) != ESP_OK) {
    Serial.println("Error setting WiFi rate");
  }

  /* Register receive callback */
  esp_now_register_recv_cb(OnDataRecv); 

  /* Add computer as peer */
  memcpy(peerInfo.peer_addr, computerAddress, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;
  
  if (esp_now_add_peer(&peerInfo) != ESP_OK){
    Serial.println("Failed to add computer as peer");
    return;
  }

  /* Init Stepper Motor */
  stepper.setMaxSpeed(MAX_SPEED);
  stepper.setAcceleration(MAX_ACCELERATION);
  stepper.setCurrentPosition(0); // Set current position as zero
  
  /* Init Enable/Disable pins */
  pinMode(ENABLE_BUTTON, INPUT_PULLUP);
  pinMode(DISABLE_BUTTON, INPUT_PULLUP);
  pinMode(ENABLE_PIN, OUTPUT);
  digitalWrite(ENABLE_PIN, HIGH); // Disable motor initially (active LOW for most drivers)
  
  /* Initialize timing variables */
  lastTime = millis();
  lastPosition = 0;
  
  Serial.println("Stepper Motor Controller Ready!");
}

void loop() 
{
  // Check enable/disable buttons
  if (digitalRead(ENABLE_BUTTON) == LOW && !enabled) { // Changed to LOW if using INPUT_PULLUP
    digitalWrite(ENABLE_PIN, LOW); // Enable stepper driver
    Serial.println("Motor enabled");
    enabled = true;
    delay(100);
    state = 1;
  }
  
  if (digitalRead(DISABLE_BUTTON) == LOW && enabled) { // Changed to LOW if using INPUT_PULLUP
    digitalWrite(ENABLE_PIN, HIGH); // Disable stepper driver
    Serial.println("Motor disabled");
    enabled = false;
    stepper.stop();
    state = 5;
  }

  switch (state) {
    case 1: {
      /* Initial idle state */
      if (enabled) {
        stepper.setCurrentPosition(0); // Reset position
        lastPosition = 0;
        lastTime = millis();
      }
      state = 2;
      break;
    }

    case 2: {
      /* Update and send motor state to computer */
      if (enabled) {
        // Run stepper motor
        stepper.run();
        
        // Update motor state
        updateMotorState();
        
        /* Send motor state to computer via ESP-NOW */
        esp_err_t result = esp_now_send(computerAddress, 
                                        (uint8_t *) &currentMotorState, 
                                        sizeof(currentMotorState));
        
        if (result != ESP_OK) {
          Serial.println("Error sending motor state");
        }
      }
      
      // Check if we received a command from computer
      if (readyToMove) {
        state = 3;
      }
      break;
    }

    case 3: {
      /* Execute command received from computer */
      if (enabled && readyToMove) {
        // Convert torque command to acceleration (simplified)
        float acceleration = receivedCommand.torque * 100.0f; // Scale factor
        acceleration = constrain(acceleration, -MAX_ACCELERATION, MAX_ACCELERATION);
        stepper.setAcceleration(abs(acceleration));
        
        // Set target position if provided
        if (receivedCommand.position != 0.0f) {
          long targetSteps = radiansToSteps(receivedCommand.position);
          stepper.moveTo(targetSteps);
        }
        
        // Set speed if velocity command provided
        if (receivedCommand.velocity != 0.0f) {
          float targetSpeed = receivedCommand.velocity * POSITION_TO_STEPS;
          targetSpeed = constrain(targetSpeed, -MAX_SPEED, MAX_SPEED);
          stepper.setSpeed(targetSpeed);
        }
        
        readyToMove = false;
      }
      
      // Go back to reading/sending motor state
      state = 2;
      break;
    }

    case 4: {
      /* Emergency stop */
      stepper.stop();
      digitalWrite(ENABLE_PIN, HIGH); // Disable driver
      enabled = false;
      Serial.println("Emergency stop!");
      state = 5;
      break;
    }

    case 5: {
      /* Idle - do nothing */
      delay(10);
      break;
    }
  }
}