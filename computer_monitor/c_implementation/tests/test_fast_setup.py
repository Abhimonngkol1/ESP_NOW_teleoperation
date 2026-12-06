#!/usr/bin/env python3
"""
Quick test script for fast C implementation
Verifies library loading and basic functionality
"""

import sys
import ctypes
import os

def test_library_load():
    """Test 1: Load C library"""
    print("Test 1: Loading C library...")
    try:
        lib_path = os.path.join(os.path.dirname(__file__), 'libespnow_fast.so')
        lib = ctypes.CDLL(lib_path)
        print("  ✅ Library loaded:", lib_path)
        return lib
    except Exception as e:
        print(f"  ❌ Failed: {e}")
        print("\n  Build it first:")
        print("    cd computer_monitor")
        print("    make libespnow_fast.so")
        return None

def test_function_signatures(lib):
    """Test 2: Define function signatures"""
    print("\nTest 2: Defining function signatures...")
    try:
        # Init
        lib.espnow_init.argtypes = [ctypes.c_char_p]
        lib.espnow_init.restype = ctypes.c_int
        
        # Callback type
        RX_CALLBACK_TYPE = ctypes.CFUNCTYPE(None, 
                                            ctypes.c_uint8,   # motor_id
                                            ctypes.c_uint16,  # seq_num
                                            ctypes.c_uint32,  # timestamp_us
                                            ctypes.c_float,   # position
                                            ctypes.c_float,   # velocity
                                            ctypes.c_float,   # torque
                                            ctypes.POINTER(ctypes.c_uint8))  # src_mac[6]
        
        lib.espnow_set_callback.argtypes = [RX_CALLBACK_TYPE]
        lib.espnow_set_callback.restype = None
        
        # Send
        lib.espnow_send.argtypes = [ctypes.c_uint8,   # motor_id
                                    ctypes.c_float,   # position
                                    ctypes.c_float,   # velocity
                                    ctypes.c_float,   # torque
                                    ctypes.c_float,   # timestamp
                                    ctypes.POINTER(ctypes.c_uint8)]  # dst_mac[6]
        lib.espnow_send.restype = ctypes.c_int
        
        # Stats
        lib.espnow_get_stats.argtypes = [ctypes.POINTER(ctypes.c_uint64),
                                         ctypes.POINTER(ctypes.c_uint64),
                                         ctypes.POINTER(ctypes.c_uint64)]
        lib.espnow_get_stats.restype = None
        
        # Shutdown
        lib.espnow_shutdown.argtypes = []
        lib.espnow_shutdown.restype = None
        
        print("  ✅ All function signatures defined")
        return True
    except Exception as e:
        print(f"  ❌ Failed: {e}")
        return False

def test_monitor_mode():
    """Test 3: Check WiFi interface monitor mode"""
    print("\nTest 3: Checking WiFi interface...")
    
    import subprocess
    try:
        # Get interface list
        result = subprocess.run(['ip', 'link', 'show'], capture_output=True, text=True)
        interfaces = []
        for line in result.stdout.split('\n'):
            if ': wl' in line or ': wlan' in line:
                iface = line.split(':')[1].strip().split('@')[0]
                interfaces.append(iface)
        
        if not interfaces:
            print("  ⚠️  No wireless interfaces found")
            print("     Common names: wlp1s0, wlan0, wlx...")
            return None
        
        print(f"  Found wireless interfaces: {interfaces}")
        
        # Check monitor mode on first interface
        iface = interfaces[0]
        result = subprocess.run(['iwconfig', iface], capture_output=True, text=True)
        
        if 'Mode:Monitor' in result.stdout:
            print(f"  ✅ {iface} is in monitor mode")
            
            # Check channel
            if 'Frequency:2.412' in result.stdout or 'Channel:1' in result.stdout:
                print(f"  ✅ {iface} is on channel 1")
                return iface
            else:
                print(f"  ⚠️  {iface} is NOT on channel 1")
                print(f"     Set channel: sudo iwconfig {iface} channel 1")
                return None
        else:
            print(f"  ⚠️  {iface} is NOT in monitor mode")
            print(f"\n  Setup instructions:")
            print(f"    sudo ifconfig {iface} down")
            print(f"    sudo iwconfig {iface} mode monitor")
            print(f"    sudo ifconfig {iface} up")
            print(f"    sudo iwconfig {iface} channel 1")
            return None
            
    except Exception as e:
        print(f"  ⚠️  Could not check: {e}")
        print("     Run 'iwconfig' manually to check")
        return None

def test_initialization(lib, interface):
    """Test 4: Initialize library (requires sudo)"""
    print(f"\nTest 4: Initializing library on {interface}...")
    
    import os
    if os.geteuid() != 0:
        print("  ⚠️  Not running as root (sudo required)")
        print("     Run: sudo python3 test_fast_setup.py")
        return False
    
    try:
        result = lib.espnow_init(interface.encode('utf-8'))
        if result == 0:
            print("  ✅ Library initialized successfully")
            
            # Test callback
            def test_callback(motor_id, seq, ts, p, v, t, mac_ptr):
                mac = ':'.join([f'{mac_ptr[i]:02X}' for i in range(6)])
                print(f"  📦 Received: Motor {motor_id}, Seq {seq}, MAC {mac}")
            
            RX_CALLBACK_TYPE = ctypes.CFUNCTYPE(None, 
                                                ctypes.c_uint8, ctypes.c_uint16, ctypes.c_uint32,
                                                ctypes.c_float, ctypes.c_float, ctypes.c_float,
                                                ctypes.POINTER(ctypes.c_uint8))
            callback = RX_CALLBACK_TYPE(test_callback)
            lib.espnow_set_callback(callback)
            print("  ✅ Callback registered")
            
            # Wait briefly for packets
            import time
            print("\n  Waiting 3 seconds for packets from ESP32...")
            time.sleep(3)
            
            # Get stats
            rx = ctypes.c_uint64()
            tx = ctypes.c_uint64()
            tx_fail = ctypes.c_uint64()
            lib.espnow_get_stats(ctypes.byref(rx), ctypes.byref(tx), ctypes.byref(tx_fail))
            
            print(f"\n  Statistics:")
            print(f"    RX: {rx.value} packets")
            print(f"    TX: {tx.value} packets")
            print(f"    TX failures: {tx_fail.value}")
            
            if rx.value > 0:
                print("  ✅ Receiving ESP-NOW packets!")
            else:
                print("  ⚠️  No packets received yet")
                print("     Make sure ESP32s are running and transmitting")
            
            lib.espnow_shutdown()
            return True
        else:
            print(f"  ❌ Initialization failed (code: {result})")
            print("     Check interface name and permissions (sudo)")
            return False
            
    except Exception as e:
        print(f"  ❌ Failed: {e}")
        return False

def main():
    print("=" * 70)
    print("Fast ESP-NOW Implementation - Setup Test")
    print("=" * 70)
    
    # Test 1: Load library
    lib = test_library_load()
    if lib is None:
        print("\n❌ FAILED: Cannot proceed without library")
        return 1
    
    # Test 2: Function signatures
    if not test_function_signatures(lib):
        print("\n❌ FAILED: Function signature mismatch")
        return 1
    
    # Test 3: Monitor mode
    interface = test_monitor_mode()
    if interface is None:
        print("\n⚠️  WARNING: Interface not ready, skipping initialization test")
        print("\n✅ Library is OK, but setup WiFi interface first")
        return 0
    
    # Test 4: Initialize (requires sudo)
    if not test_initialization(lib, interface):
        print("\n⚠️  WARNING: Initialization test failed")
        print("   Library is OK, check interface setup and permissions")
        return 0
    
    print("\n" + "=" * 70)
    print("✅ ALL TESTS PASSED!")
    print("=" * 70)
    print("\nReady to run:")
    print(f"  sudo python3 monitor_fast_c.py {interface} <mac1> <mac2>")
    print("\nGet MAC addresses from ESP32 serial output or run:")
    print(f"  sudo ./espnow_receiver {interface}")
    print("=" * 70)
    
    return 0

if __name__ == '__main__':
    sys.exit(main())
