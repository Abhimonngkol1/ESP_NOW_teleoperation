/*
 * MKS SERVO 5010 Motor Encoder Test - ANALOG VERSION
 * Tests the magnetic encoder from Amkerbase on MKS SERVO 5010
 * 
 * Hardware:
 * - MKS SERVO 5010 motor
 * - Analog magnetic encoder (0-3.3V output)
 * - ESP32 GPIO 27 (ADC pin)
 */

#include <Arduino.h>

// ============================================================================
// Analog Encoder Configuration
// ============================================================================

#define ENCODER_PIN 27  // ADC1 channel (safe with WiFi)

// Calibration values (measure with motor at 0° and 360°)
#define ADC_MIN 0       // ADC value at 0°
#define ADC_MAX 4095    // ADC value at 360°

// Filtering for noise reduction
#define NUM_SAMPLES 10  // Average this many samples

// ============================================================================
// Global Variables
// ============================================================================

uint16_t raw_adc = 0;
float angle_degrees = 0.0;
float angle_radians = 0.0;
float voltage = 0.0;

// Statistics
uint16_t adc_min = 4095;
uint16_t adc_max = 0;
float angle_velocity = 0.0;  // rad/s
float last_angle = 0.0;
unsigned long last_read_time = 0;

// Calibration mode
bool calibration_mode = false;
uint16_t calibration_min = 4095;
uint16_t calibration_max = 0;

unsigned long last_print = 0;

// ============================================================================
// Encoder Functions
// ============================================================================

uint16_t readEncoderFiltered() {
    // Average multiple samples to reduce noise
    uint32_t sum = 0;
    for (int i = 0; i < NUM_SAMPLES; i++) {
        sum += analogRead(ENCODER_PIN);
        delayMicroseconds(10);
    }
    return sum / NUM_SAMPLES;
}

void readEncoderData() {
    unsigned long current_time = micros();
    
    // Read filtered ADC
    raw_adc = readEncoderFiltered();
    
    // Update min/max for statistics
    if (raw_adc < adc_min) adc_min = raw_adc;
    if (raw_adc > adc_max) adc_max = raw_adc;
    
    // Calibration mode tracking
    if (calibration_mode) {
        if (raw_adc < calibration_min) calibration_min = raw_adc;
        if (raw_adc > calibration_max) calibration_max = raw_adc;
    }
    
    // Convert to voltage (ESP32 ADC: 0-4095 = 0-3.3V)
    voltage = (raw_adc / 4095.0) * 3.3;
    
    // Map ADC to angle (0-4095 → 0-360°)
    angle_degrees = ((float)(raw_adc - ADC_MIN) / (ADC_MAX - ADC_MIN)) * 360.0;
    angle_radians = angle_degrees * PI / 180.0;
    
    // Calculate velocity
    if (last_read_time > 0) {
        float dt = (current_time - last_read_time) / 1000000.0;  // Convert to seconds
        float angle_diff = angle_radians - last_angle;
        
        // Handle wraparound
        if (angle_diff > PI) angle_diff -= 2.0 * PI;
        if (angle_diff < -PI) angle_diff += 2.0 * PI;
        
        angle_velocity = angle_diff / dt;
    }
    
    last_angle = angle_radians;
    last_read_time = current_time;
}

void printEncoderData() {
    Serial.println("\n========================================");
    Serial.println("MKS SERVO 5010 - Analog Encoder Data");
    Serial.println("========================================");
    
    Serial.print("Raw ADC:      ");
    Serial.print(raw_adc);
    Serial.print(" (0-4095)");
    Serial.print("  Range: [");
    Serial.print(adc_min);
    Serial.print(" - ");
    Serial.print(adc_max);
    Serial.println("]");
    
    Serial.print("Voltage:      ");
    Serial.print(voltage, 3);
    Serial.println(" V");
    
    Serial.print("Angle:        ");
    Serial.print(angle_degrees, 2);
    Serial.println(" degrees");
    
    Serial.print("Angle:        ");
    Serial.print(angle_radians, 4);
    Serial.println(" radians");
    
    Serial.print("Velocity:     ");
    Serial.print(angle_velocity, 2);
    Serial.println(" rad/s");
    
    Serial.print("Resolution:   ");
    float resolution_deg = 360.0 / 4096.0;
    Serial.print(resolution_deg, 3);
    Serial.println(" deg/count (0.088°)");
    
    // Calibration status
    Serial.print("\nCalibration:  ");
    if (ADC_MIN == 0 && ADC_MAX == 4095) {
        Serial.println("NOT CALIBRATED (using full range)");
        Serial.println("              Run 'r' to calibrate");
    } else {
        Serial.print("Min=");
        Serial.print(ADC_MIN);
        Serial.print(", Max=");
        Serial.println(ADC_MAX);
        float usage = ((ADC_MAX - ADC_MIN) * 100.0) / 4095.0;
        Serial.print("              Using ");
        Serial.print(usage, 1);
        Serial.println("% of ADC range");
    }
    
    // Warnings
    if (raw_adc < 100 || raw_adc > 3995) {
        Serial.println("\n⚠️  WARNING: ADC near limits!");
        Serial.println("   Encoder might be clipping - check wiring");
    }
    
    if ((adc_max - adc_min) < 500) {
        Serial.println("\n⚠️  WARNING: Small ADC range!");
        Serial.println("   Poor resolution - rotate motor full 360° to check");
    }
    
    Serial.println("========================================\n");
}

void printHelp() {
    Serial.println("\n========================================");
    Serial.println("Commands:");
    Serial.println("  r - Start calibration (rotate motor 360°)");
    Serial.println("  e - End calibration & save values");
    Serial.println("  c - Clear calibration");
    Serial.println("  s - Show current data");
    Serial.println("  h - Show this help");
    Serial.println("========================================\n");
}

// ============================================================================
// Setup
// ============================================================================

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("\n\n========================================");
    Serial.println("MKS SERVO 5010 - Analog Encoder Test");
    Serial.println("========================================");
    Serial.println("ADC Pin: GPIO 27");
    Serial.println("Resolution: 12-bit (0-4095)");
    Serial.println("Voltage Range: 0-3.3V");
    Serial.println("========================================\n");
    
    // Configure ADC
    analogReadResolution(12);  // 12-bit resolution
    analogSetAttenuation(ADC_11db);  // 0-3.3V range
    
    // DEBUG: Test ADC pin directly
    Serial.println("🔍 DEBUG: Testing ADC pin...");
    delay(100);
    for (int i = 0; i < 5; i++) {
        uint16_t test_read = analogRead(ENCODER_PIN);
        Serial.printf("   Test read %d: %d\n", i+1, test_read);
        delay(200);
    }
    Serial.println();
    
    // Test if pin is working at all
    uint16_t avg = 0;
    for (int i = 0; i < 10; i++) {
        avg += analogRead(ENCODER_PIN);
        delay(10);
    }
    avg /= 10;
    
    if (avg == 0) {
        Serial.println("❌ ERROR: ADC reads 0!");
        Serial.println("   Possible issues:");
        Serial.println("   1. Encoder not powered (check VCC+GND)");
        Serial.println("   2. Wrong GPIO pin (try GPIO 34, 35, 36, 39)");
        Serial.println("   3. Signal wire not connected to GPIO 27");
        Serial.println("   4. Encoder might be digital (I2C/SPI), not analog");
        Serial.println("\n   Measure signal wire with multimeter while rotating");
        Serial.println("   Should see 0-3.3V change\n");
    } else if (avg > 4000) {
        Serial.println("⚠️  WARNING: ADC reads maximum!");
        Serial.println("   Signal might be stuck at VCC");
        Serial.println("   Check signal wire connection\n");
    } else {
        Serial.printf("✅ ADC working! Average: %d\n\n", avg);
    }
    
    printHelp();
    
    Serial.println("Reading encoder...\n");
}

// ============================================================================
// Loop
// ============================================================================

void loop() {
    // Read encoder continuously
    readEncoderData();
    
    // Print every 500ms
    if (millis() - last_print >= 500) {
        last_print = millis();
        printEncoderData();
        
        if (calibration_mode) {
            Serial.println("🔧 CALIBRATION MODE - Rotate motor through full 360°");
            Serial.print("   Current range: ");
            Serial.print(calibration_min);
            Serial.print(" - ");
            Serial.println(calibration_max);
            Serial.println("   Press 'e' when done");
        }
    }
    
    // Handle serial commands
    if (Serial.available()) {
        char cmd = Serial.read();
        
        switch (cmd) {
            case 'r':
            case 'R':
                Serial.println("\n🔧 Starting calibration...");
                Serial.println("   Slowly rotate motor through full 360°");
                Serial.println("   Press 'e' when done");
                calibration_mode = true;
                calibration_min = 4095;
                calibration_max = 0;
                break;
                
            case 'e':
            case 'E':
                if (calibration_mode) {
                    Serial.println("\n✅ Calibration complete!");
                    Serial.print("   Min ADC: ");
                    Serial.println(calibration_min);
                    Serial.print("   Max ADC: ");
                    Serial.println(calibration_max);
                    Serial.println("\n   Update these values in code:");
                    Serial.print("   #define ADC_MIN ");
                    Serial.println(calibration_min);
                    Serial.print("   #define ADC_MAX ");
                    Serial.println(calibration_max);
                    calibration_mode = false;
                }
                break;
                
            case 'c':
            case 'C':
                Serial.println("\n🗑️  Clearing calibration...");
                adc_min = 4095;
                adc_max = 0;
                calibration_mode = false;
                break;
                
            case 's':
            case 'S':
                printEncoderData();
                break;
                
            case 'h':
            case 'H':
                printHelp();
                break;
        }
    }
}
