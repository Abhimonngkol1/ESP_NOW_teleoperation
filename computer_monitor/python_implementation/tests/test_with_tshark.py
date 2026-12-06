#!/usr/bin/env python3
"""
Quick packet counter using tshark (command-line Wireshark)
Useful when you can't use Wireshark GUI
"""

import subprocess
import sys
import time
import signal
import re

def run_tshark_test(interface, duration=10, filter_str=None):
    """
    Run tshark for a specified duration and count packets
    
    Args:
        interface: WiFi interface to monitor
        duration: How long to capture (seconds)
        filter_str: Optional Wireshark display filter
    """
    print(f"Capturing packets on {interface} for {duration}s...")
    
    # Build tshark command
    cmd = [
        "tshark",
        "-i", interface,
        "-a", f"duration:{duration}",
        "-q",  # Quiet mode
        "-z", "io,stat,1"  # 1-second statistics
    ]
    
    if filter_str:
        cmd.extend(["-Y", filter_str])
    
    try:
        # Run tshark
        result = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=duration + 5
        )
        
        return result.stdout + result.stderr
    
    except subprocess.TimeoutExpired:
        print("⚠️  Tshark timed out")
        return ""
    except FileNotFoundError:
        print("❌ tshark not found! Install with: sudo apt install tshark")
        return ""
    except Exception as e:
        print(f"❌ Error: {e}")
        return ""

def parse_packet_count(output):
    """Extract total packet count from tshark output"""
    # Look for lines like: "| Interval |  Frames  |    Bytes    |"
    # followed by actual data
    total_packets = 0
    
    for line in output.split('\n'):
        # Match lines with packet counts
        match = re.search(r'\|\s+\d+\s+<>\s+\d+\s+\|\s+(\d+)\s+\|', line)
        if match:
            total_packets += int(match.group(1))
    
    return total_packets

def main():
    if len(sys.argv) < 2:
        print("Usage: sudo python3 test_with_tshark.py <interface> [duration]")
        print("Example: sudo python3 test_with_tshark.py wlp1s0 10")
        sys.exit(1)
    
    interface = sys.argv[1]
    duration = int(sys.argv[2]) if len(sys.argv) > 2 else 10
    
    print("="*70)
    print("  Tshark Packet Capture Test")
    print("="*70)
    print(f"Interface: {interface}")
    print(f"Duration:  {duration}s")
    print("")
    
    # Test 1: All packets
    print("Test 1: Capturing ALL packets...")
    print("-"*70)
    output = run_tshark_test(interface, duration)
    
    if output:
        packets = parse_packet_count(output)
        print(f"\n✅ Total packets: {packets}")
        print(f"   Rate: {packets/duration:.1f} packets/second")
        
        if packets == 0:
            print("\n❌ NO PACKETS CAPTURED!")
            print("   This indicates a HARDWARE or DRIVER problem")
            print("   See WIRESHARK_DEBUGGING.md for troubleshooting")
            return
    else:
        print("❌ Failed to capture packets")
        return
    
    print("\n")
    
    # Test 2: ESP-NOW packets only
    print("Test 2: Capturing ESP-NOW packets (management action frames)...")
    print("-"*70)
    espnow_filter = "wlan.fc.type == 0 && wlan.fc.subtype == 13"
    output = run_tshark_test(interface, duration, espnow_filter)
    
    if output:
        packets = parse_packet_count(output)
        print(f"\n✅ ESP-NOW packets: {packets}")
        print(f"   Rate: {packets/duration:.1f} packets/second")
        
        if packets == 0:
            print("\n⚠️  NO ESP-NOW PACKETS!")
            print("   Possible causes:")
            print("   1. ESP32s not transmitting")
            print("   2. ESP32s on different channel")
            print("   3. ESP-NOW signature not present")
            print("")
            print("   Next steps:")
            print("   • Check ESP32 serial output")
            print("   • Run: sudo python3 test_channel_scan.py", interface)
        else:
            print("\n✅ RECEIVING ESP-NOW PACKETS!")
            print("   If Python scripts still don't see them,")
            print("   the issue is with Python/Scapy filtering.")
    
    print("\n" + "="*70)
    print("For detailed packet inspection, use Wireshark:")
    print(f"  sudo wireshark -i {interface} -k")
    print("="*70)

if __name__ == "__main__":
    main()
