#!/usr/bin/env python3
"""
Comprehensive test to check packet reception step by step
"""
import sys
import time
from scapy.all import sniff, RadioTap, Dot11

# Target MAC addresses
MOTOR1_MAC = "a8:42:e3:ca:2d:e4"
MOTOR2_MAC = "ac:67:b2:2a:7a:40"

packet_count = 0
espnow_count = 0
from_motor1 = 0
from_motor2 = 0

def packet_callback(packet):
    global packet_count, espnow_count, from_motor1, from_motor2
    
    packet_count += 1
    
    if packet.haslayer(Dot11):
        # Get source and destination MACs
        src = packet.addr2 if packet.addr2 else "Unknown"
        dst = packet.addr1 if packet.addr1 else "Unknown"
        
        # Check if it's an ESP-NOW packet (Action frame)
        if packet.type == 0 and packet.subtype == 13:  # Action frame
            espnow_count += 1
            
            if src.lower() == MOTOR1_MAC.lower():
                from_motor1 += 1
                print(f"✓ Motor 1 packet #{from_motor1}: {src} -> {dst}")
            elif src.lower() == MOTOR2_MAC.lower():
                from_motor2 += 1
                print(f"✓ Motor 2 packet #{from_motor2}: {src} -> {dst}")
            else:
                print(f"  ESP-NOW from other device: {src} -> {dst}")
    
    # Print summary every 100 packets
    if packet_count % 100 == 0:
        print(f"--- Total: {packet_count} packets, {espnow_count} ESP-NOW, "
              f"Motor1: {from_motor1}, Motor2: {from_motor2} ---")

def main():
    if len(sys.argv) < 2:
        print("Usage: sudo python3 test_comprehensive.py <interface>")
        sys.exit(1)
    
    interface = sys.argv[1]
    
    print(f"Starting comprehensive packet capture test on {interface}")
    print(f"Monitoring for Motor 1: {MOTOR1_MAC}")
    print(f"Monitoring for Motor 2: {MOTOR2_MAC}")
    print("Press Ctrl+C to stop\n")
    
    try:
        # Capture all packets
        sniff(iface=interface, prn=packet_callback, store=False)
    except KeyboardInterrupt:
        print(f"\n\n=== FINAL RESULTS ===")
        print(f"Total packets received: {packet_count}")
        print(f"ESP-NOW packets: {espnow_count}")
        print(f"From Motor 1: {from_motor1}")
        print(f"From Motor 2: {from_motor2}")
        
        if packet_count == 0:
            print("\n⚠️  NO PACKETS RECEIVED AT ALL!")
            print("Possible issues:")
            print("  - Interface not in monitor mode")
            print("  - Wrong channel")
            print("  - Permission issues")
        elif espnow_count == 0:
            print("\n⚠️  Packets received but NO ESP-NOW packets!")
            print("Possible issues:")
            print("  - ESP32s not transmitting")
            print("  - Wrong channel")
        elif from_motor1 == 0:
            print("\n⚠️  Motor 1 packets NOT received!") 
            print("Possible issues:")
            print("  - Motor 1 ESP32 not transmitting")
            print("  - Wrong peer address configured")
            print("  - Signal strength/range issue")
        elif from_motor2 == 0:
            print("\n⚠️  Motor 2 packets NOT received!")
            print("Possible issues:")
            print("  - Motor 2 ESP32 not transmitting")
            print("  - Wrong peer address configured")
            print("  - Signal strength/range issue")
        else:
            print("\n✓ Both motors detected successfully!")

if __name__ == "__main__":
    main()
