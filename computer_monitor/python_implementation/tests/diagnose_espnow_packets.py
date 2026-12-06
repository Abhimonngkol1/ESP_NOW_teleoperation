#!/usr/bin/env python3
"""
Diagnostic tool to see what packets ESPythoNOW is receiving
Helps debug why monitor_with_metrics.py isn't getting ESP32 packets
"""

from ESPythoNOW import ESPythoNow
import time
import sys

packet_count = 0
packet_sizes = {}
packet_macs = {}

def diagnostic_callback(from_mac, to_mac, msg):
    """Simple callback that just counts and reports packets"""
    global packet_count, packet_sizes, packet_macs
    
    packet_count += 1
    msg_len = len(msg)
    
    # Track packet sizes
    if msg_len not in packet_sizes:
        packet_sizes[msg_len] = 0
    packet_sizes[msg_len] += 1
    
    # Track source MACs
    if from_mac not in packet_macs:
        packet_macs[from_mac] = 0
    packet_macs[from_mac] += 1
    
    # Print first 10 packets in detail
    if packet_count <= 10:
        print(f"\n📦 Packet #{packet_count}:")
        print(f"   From: {from_mac}")
        print(f"   To:   {to_mac}")
        print(f"   Size: {msg_len} bytes")
        if msg_len > 0:
            print(f"   First 8 bytes (hex): {msg[:min(8, msg_len)].hex()}")
            print(f"   First 8 bytes (dec): {[b for b in msg[:min(8, msg_len)]]}")

def main():
    if len(sys.argv) < 2:
        print("Usage: sudo python3 diagnose_espnow_packets.py <interface>")
        print("Example: sudo python3 diagnose_espnow_packets.py wlp1s0")
        sys.exit(1)
    
    interface = sys.argv[1]
    
    print("="*70)
    print("  ESPythoNOW Packet Diagnostic Tool")
    print("="*70)
    print(f"Interface: {interface}")
    print("")
    
    # Check prerequisites
    print("🔍 Checking prerequisites...")
    print("")
    
    # Check 1: Interface exists
    import os
    if not os.path.exists(f"/sys/class/net/{interface}"):
        print(f"❌ Interface {interface} does not exist!")
        print(f"   Available interfaces:")
        for iface in os.listdir("/sys/class/net"):
            print(f"      - {iface}")
        sys.exit(1)
    print(f"✅ Interface {interface} exists")
    
    # Check 2: Interface is up
    try:
        with open(f"/sys/class/net/{interface}/operstate", "r") as f:
            state = f.read().strip()
        if state != "up" and state != "unknown":
            print(f"⚠️  Interface is {state}, trying to bring it up...")
            os.system(f"sudo ip link set {interface} up")
        else:
            print(f"✅ Interface is up")
    except:
        print(f"⚠️  Could not check interface state")
    
    # Check 3: Monitor mode
    try:
        import subprocess
        result = subprocess.run(["iwconfig", interface], 
                              capture_output=True, text=True)
        if "Mode:Monitor" not in result.stdout:
            print(f"❌ Interface NOT in monitor mode!")
            print(f"   Current mode: {result.stdout}")
            print(f"")
            print(f"   Fix with: sudo bash prep.sh {interface} 1")
            sys.exit(1)
        print(f"✅ Interface in monitor mode")
    except Exception as e:
        print(f"⚠️  Could not check monitor mode: {e}")
    
    print("")
    print("="*70)
    print(f"Duration: 10 seconds")
    print("")
    print("This tool will show:")
    print("  • How many packets ESPythoNOW receives")
    print("  • Packet sizes and source MACs")
    print("  • First 10 packets in detail")
    print("")
    
    # Test 1: accept_all=True (should get everything)
    print("Test 1: accept_all=True, accept_broadcast=True")
    print("-"*70)
    
    try:
        espnow = ESPythoNow(
            interface=interface,
            callback=diagnostic_callback,
            accept_all=True,
            accept_broadcast=True
        )
        
        # Prepare is called automatically by start(), but we can call it early to see the filter
        espnow.prepare()
        print(f"📡 Scapy filter: {espnow.filter}")
        print("")
        
        espnow.start()
        print("✅ Listening for 10 seconds...\n")
        
        start_time = time.time()
        last_report = start_time
        
        while time.time() - start_time < 10:
            time.sleep(1)
            elapsed = time.time() - start_time
            print(f"[{elapsed:.0f}s] Packets received: {packet_count} ({packet_count/elapsed:.1f} pkt/s)")
        
        # Stop the AsyncSniffer (ESPythoNOW doesn't have .stop(), use .listener.stop())
        if espnow.listener:
            espnow.listener.stop()
        
        # Print summary
        print("\n" + "="*70)
        print("  SUMMARY")
        print("="*70)
        print(f"Total packets: {packet_count}")
        print(f"Average rate: {packet_count/10:.1f} packets/second")
        print("")
        
        print("Packet sizes:")
        for size in sorted(packet_sizes.keys()):
            count = packet_sizes[size]
            pct = (count / packet_count * 100) if packet_count > 0 else 0
            print(f"  {size:3d} bytes: {count:5d} packets ({pct:5.1f}%)")
        
        print("\nSource MACs:")
        for mac in sorted(packet_macs.keys(), key=lambda x: packet_macs[x], reverse=True):
            count = packet_macs[mac]
            pct = (count / packet_count * 100) if packet_count > 0 else 0
            print(f"  {mac}: {count:5d} packets ({pct:5.1f}%)")
        
        print("")
        
        if packet_count == 0:
            print("❌ NO PACKETS RECEIVED!")
            print("")
            print("Possible issues:")
            print("  1. Interface not in monitor mode")
            print("     → Run: sudo bash prep.sh {} 1".format(interface))
            print("  2. ESP32s not transmitting")
            print("     → Check ESP32 serial output")
            print("  3. Wrong WiFi channel")
            print("     → ESP32s and interface must be on same channel")
            print("  4. ESP-NOW filter too restrictive")
            print("     → Check ESPythoNOW filter settings")
        elif packet_count < 100:
            print("⚠️  LOW PACKET RATE")
            print("")
            print("Expected: ~1000 packets/sec (2 motors @ 500Hz)")
            print(f"Received: {packet_count/10:.1f} packets/sec")
            print("")
            print("Possible issues:")
            print("  1. Packet filter too restrictive (check filter above)")
            print("  2. ESP32s transmitting at lower rate")
            print("  3. High packet loss / interference")
        else:
            print("✅ RECEIVING PACKETS!")
            print("")
            print("Expected packet size: 24 bytes (MotorState struct)")
            if 24 in packet_sizes:
                print(f"✅ Found {packet_sizes[24]} packets of 24 bytes")
            else:
                print("⚠️  No 24-byte packets found")
                print(f"   Actual sizes: {list(packet_sizes.keys())}")
        
        print("="*70)
        
    except KeyboardInterrupt:
        print("\n\nInterrupted by user")
    except Exception as e:
        print(f"\n❌ Error: {e}")
        import traceback
        traceback.print_exc()

if __name__ == "__main__":
    main()
