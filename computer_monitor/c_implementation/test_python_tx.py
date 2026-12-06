#!/usr/bin/env python3
"""
Quick test: Send ESP-NOW packet using Python (known working)
This confirms if the issue is with C packet format or ESP32 configuration
"""
import sys
sys.path.append('/mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation/core')

from ESPythoNOW import ESPythoNow
import struct
import time

if len(sys.argv) < 2:
    print("Usage: sudo python3 test_python_tx.py <interface>")
    sys.exit(1)

interface = sys.argv[1]
esp_mac = "FF:FF:FF:FF:FF:FF"  # Broadcast

print("=== Python ESP-NOW TX Test ===")
print(f"Interface: {interface}")
print(f"Target: {esp_mac} (broadcast)")
print()

# Create ESP-NOW instance
esp = ESPythoNow(interface, accept_broadcast=True)
esp.start()

time.sleep(0.5)

# Send test command (motor_id=1, torque=0.5)
motor_id = 1
torque = 0.5
payload = struct.pack('<Bf', motor_id, torque)  # Little-endian: uint8 + float

print(f"Sending: motor_id={motor_id}, torque={torque}")
print(f"Payload ({len(payload)} bytes): {payload.hex()}")
print()

esp.send(esp_mac, payload)

print("✓ Packet sent via Python/Scapy")
print()
print("Check ESP32 serial to see if it received the packet.")
print("If ESP32 receives this but NOT the C version,")
print("then the C packet format is wrong.")
