/*
 * Test Struct Parsing - Verify we're unpacking correctly
 * 
 * This program simulates receiving the test packets and shows
 * exactly what values we extract from the raw bytes.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Motor state struct - MUST match bilateral_teleop_full_cv1.c
typedef struct __attribute__((packed)) {
    uint8_t motor_id;      // Offset 0 (1 byte)
    uint16_t seq_num;      // Offset 1-2 (2 bytes, little endian)
    uint8_t padding;       // Offset 3 (1 byte)
    uint32_t timestamp_us; // Offset 4-7 (4 bytes, little endian)
    float position;        // Offset 8-11 (4 bytes)
    float velocity;        // Offset 12-15 (4 bytes)
    float torque;          // Offset 16-19 (4 bytes)
} MotorState;

int main() {
    printf("Motor state struct size: %lu bytes\n\n", sizeof(MotorState));
    
    // Simulate Packet #0 from comprehensive test
    // Header (0x01) + 20 data bytes + 4 CRC bytes = 25 total
    uint8_t packet_0[25] = {
        0x01,                               // [0] Header (ESP-NOW adds this)
        0x00,                               // [1] motor_id = 0
        0x00, 0x10,                         // [2-3] seq_num = 0x1000 (4096)
        0x00,                               // [4] padding = 0
        0x40, 0x42, 0x0F, 0x00,            // [5-8] timestamp = 0x000F4240 (1000000)
        0x00, 0x00, 0x00, 0x00,            // [9-12] position = 0.0
        0x00, 0x00, 0x00, 0x00,            // [13-16] velocity = 0.0
        0x00, 0x00, 0x00, 0x00,            // [17-20] torque = 0.0
        0x69, 0x55, 0x4E, 0xAE             // [21-24] CRC (ignore)
    };
    
    // Simulate Packet #1 from comprehensive test
    uint8_t packet_1[25] = {
        0x01,                               // [0] Header
        0x11,                               // [1] motor_id = 0x11 (17)
        0x11, 0x11,                         // [2-3] seq_num = 0x1111 (4369)
        0x11,                               // [4] padding = 0x11
        0x47, 0xF4, 0x10, 0x00,            // [5-8] timestamp = 0x0010F447 (1111111)
        0xCD, 0xCC, 0x8C, 0x3F,            // [9-12] position = 1.1
        0x9A, 0x99, 0x31, 0x41,            // [13-16] velocity = 11.1
        0x33, 0x33, 0xDE, 0x42,            // [17-20] torque = 111.1
        0x9F, 0xCB, 0x43, 0x9D             // [21-24] CRC
    };
    
    printf("═══════════════════════════════════════════════════════════════\n");
    printf("PACKET #0 TEST\n");
    printf("═══════════════════════════════════════════════════════════════\n");
    
    // Skip header byte (byte 0) and copy 20 data bytes
    MotorState state0;
    memcpy(&state0, packet_0 + 1, sizeof(MotorState));
    
    printf("Expected values:\n");
    printf("  motor_id:     0x00 (0)\n");
    printf("  seq_num:      0x1000 (4096)\n");
    printf("  padding:      0x00 (0)\n");
    printf("  timestamp_us: 0x000F4240 (1000000)\n");
    printf("  position:     0.0\n");
    printf("  velocity:     0.0\n");
    printf("  torque:       0.0\n\n");
    
    printf("Parsed values:\n");
    printf("  motor_id:     0x%02X (%u) %s\n", state0.motor_id, state0.motor_id,
           state0.motor_id == 0 ? "✓" : "✗");
    printf("  seq_num:      0x%04X (%u) %s\n", state0.seq_num, state0.seq_num,
           state0.seq_num == 0x1000 ? "✓" : "✗");
    printf("  padding:      0x%02X (%u) %s\n", state0.padding, state0.padding,
           state0.padding == 0 ? "✓" : "✗");
    printf("  timestamp_us: 0x%08X (%u) %s\n", state0.timestamp_us, state0.timestamp_us,
           state0.timestamp_us == 1000000 ? "✓" : "✗");
    printf("  position:     %.6f %s\n", state0.position,
           state0.position == 0.0f ? "✓" : "✗");
    printf("  velocity:     %.6f %s\n", state0.velocity,
           state0.velocity == 0.0f ? "✓" : "✗");
    printf("  torque:       %.6f %s\n", state0.torque,
           state0.torque == 0.0f ? "✓" : "✗");
    
    printf("\n");
    printf("═══════════════════════════════════════════════════════════════\n");
    printf("PACKET #1 TEST\n");
    printf("═══════════════════════════════════════════════════════════════\n");
    
    MotorState state1;
    memcpy(&state1, packet_1 + 1, sizeof(MotorState));
    
    printf("Expected values:\n");
    printf("  motor_id:     0x11 (17)\n");
    printf("  seq_num:      0x1111 (4369)\n");
    printf("  padding:      0x11 (17)\n");
    printf("  timestamp_us: 0x0010F447 (1111111)\n");
    printf("  position:     1.1\n");
    printf("  velocity:     11.1\n");
    printf("  torque:       111.1\n\n");
    
    printf("Parsed values:\n");
    printf("  motor_id:     0x%02X (%u) %s\n", state1.motor_id, state1.motor_id,
           state1.motor_id == 0x11 ? "✓" : "✗");
    printf("  seq_num:      0x%04X (%u) %s\n", state1.seq_num, state1.seq_num,
           state1.seq_num == 0x1111 ? "✓" : "✗");
    printf("  padding:      0x%02X (%u) %s\n", state1.padding, state1.padding,
           state1.padding == 0x11 ? "✓" : "✗");
    printf("  timestamp_us: 0x%08X (%u) %s\n", state1.timestamp_us, state1.timestamp_us,
           state1.timestamp_us == 1111111 ? "✓" : "✗");
    printf("  position:     %.6f (expect ~1.1) %s\n", state1.position,
           (state1.position > 1.09 && state1.position < 1.11) ? "✓" : "✗");
    printf("  velocity:     %.6f (expect ~11.1) %s\n", state1.velocity,
           (state1.velocity > 11.0 && state1.velocity < 11.2) ? "✓" : "✗");
    printf("  torque:       %.6f (expect ~111.1) %s\n", state1.torque,
           (state1.torque > 111.0 && state1.torque < 111.2) ? "✓" : "✗");
    
    printf("\n");
    
    // Check if all passed
    int all_pass = 1;
    if (state0.motor_id != 0) all_pass = 0;
    if (state0.seq_num != 0x1000) all_pass = 0;
    if (state0.timestamp_us != 1000000) all_pass = 0;
    if (state1.motor_id != 0x11) all_pass = 0;
    if (state1.seq_num != 0x1111) all_pass = 0;
    if (state1.timestamp_us != 1111111) all_pass = 0;
    if (state1.torque < 111.0 || state1.torque > 111.2) all_pass = 0;
    
    if (all_pass) {
        printf("✅ ALL TESTS PASSED - Struct unpacking is CORRECT!\n");
        return 0;
    } else {
        printf("❌ TESTS FAILED - Struct unpacking has issues!\n");
        return 1;
    }
}
