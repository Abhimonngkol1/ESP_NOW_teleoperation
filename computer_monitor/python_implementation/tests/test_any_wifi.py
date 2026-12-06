
"""
Simple test to check if monitor mode is receiving ANY WiFi packets at all
"""
import sys
from scapy.all import sniff, Dot11

packet_count = 0

def callback(pkt):
    global packet_count
    packet_count += 1
    if pkt.haslayer(Dot11):
        # Get payload size
        payload_size = len(pkt) if pkt else 0
        print(f"Packet #{packet_count}: Type={pkt.type}, Subtype={pkt.subtype}, "
              f"From={pkt.addr2 if pkt.addr2 else 'N/A'}, Size={payload_size} bytes")
        if packet_count >= 30:
            return True  # Stop after 30 packets

def main():
    if len(sys.argv) < 2:
        print("Usage: sudo python3 test_any_wifi.py <interface>")
        sys.exit(1)
    
    interface = sys.argv[1]
    print(f"Testing if {interface} can receive ANY WiFi packets...")
    print("This should detect nearby WiFi routers, phones, etc.\n")
    
    try:
        sniff(iface=interface, prn=callback, stop_filter=lambda x: packet_count >= 30, 
              timeout=10, store=False)
    except Exception as e:
        print(f"Error: {e}")
    
    print(f"\n{'='*50}")
    if packet_count > 0:
        print(f"✓ SUCCESS: Received {packet_count} WiFi packets")
        print("Monitor mode is working!")
    else:
        print("⚠️  FAILED: No WiFi packets received")
        print("Monitor mode may not be working properly")

if __name__ == "__main__":
    main()
