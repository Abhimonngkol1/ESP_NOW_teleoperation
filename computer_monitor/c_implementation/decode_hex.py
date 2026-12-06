#!/usr/bin/env python3
"""
Decode ESP-NOW packet from hex dump to verify struct layout
"""

import struct
import sys

def decode_packet(hex_string):
    """Decode 24-byte MotorState packet from hex string"""
    
    # Remove spaces and newlines
    hex_string = hex_string.replace(' ', '').replace('\n', '').replace('\r', '')
    
    # Convert to bytes
    data = bytes.fromhex(hex_string)
    
    if len(data) < 24:
        print(f"❌ Error: Only {len(data)} bytes, need 24")
        return
    
    print(f"📦 Decoding {len(data)} bytes...")
    print(f"Raw hex: {data.hex().upper()}")
    print()
    
    # Try different struct layouts
    print("=" * 70)
    print("ATTEMPT 1: Current C struct (with padding)")
    print("=" * 70)
    try:
        # '<BxHxxxxIfff' = motor_id, pad, seq_num, 4 pads, timestamp, 3 floats
        motor_id, seq_num, timestamp, pos, vel, torque = struct.unpack('<BxHxxxxIfff', data[:24])
        print(f"Motor ID:  {motor_id}")
        print(f"Seq Num:   {seq_num}")
        print(f"Timestamp: {timestamp} us ({timestamp/1e6:.3f} s)")
        print(f"Position:  {pos:.6f} rad ({pos*180/3.14159:.2f}°)")
        print(f"Velocity:  {vel:.6f} rad/s")
        print(f"Torque:    {torque:.6f} N⋅m")
        
        # Validation
        valid = True
        if motor_id not in [1, 2]:
            print(f"  ⚠️ Motor ID {motor_id} suspicious (should be 1 or 2)")
            valid = False
        if abs(pos) > 10:
            print(f"  ⚠️ Position {pos} suspicious (should be 0-6.28)")
            valid = False
        if valid:
            print("  ✅ Looks valid!")
    except Exception as e:
        print(f"❌ Failed: {e}")
    
    print()
    print("=" * 70)
    print("ATTEMPT 2: ESP32 struct WITHOUT extra padding")
    print("=" * 70)
    try:
        # '<BHxIfff' = motor_id, seq_num, pad, timestamp, 3 floats
        motor_id, seq_num, timestamp, pos, vel, torque = struct.unpack('<BHxIfff', data[:24])
        print(f"Motor ID:  {motor_id}")
        print(f"Seq Num:   {seq_num}")
        print(f"Timestamp: {timestamp} us ({timestamp/1e6:.3f} s)")
        print(f"Position:  {pos:.6f} rad ({pos*180/3.14159:.2f}°)")
        print(f"Velocity:  {vel:.6f} rad/s")
        print(f"Torque:    {torque:.6f} N⋅m")
        
        # Validation
        valid = True
        if motor_id not in [1, 2]:
            print(f"  ⚠️ Motor ID {motor_id} suspicious (should be 1 or 2)")
            valid = False
        if abs(pos) > 10:
            print(f"  ⚠️ Position {pos} suspicious (should be 0-6.28)")
            valid = False
        if valid:
            print("  ✅ Looks valid!")
    except Exception as e:
        print(f"❌ Failed: {e}")
    
    print()
    print("=" * 70)
    print("ATTEMPT 3: Byte-by-byte manual decode")
    print("=" * 70)
    
    print(f"Byte 0:     {data[0]:02X} = {data[0]}")
    print(f"Byte 1-2:   {data[1]:02X} {data[2]:02X} = {struct.unpack('<H', data[1:3])[0]} (little-endian uint16)")
    print(f"Byte 3:     {data[3]:02X} = {data[3]}")
    print(f"Byte 4-7:   {data[4]:02X} {data[5]:02X} {data[6]:02X} {data[7]:02X} = {struct.unpack('<I', data[4:8])[0]} (little-endian uint32)")
    print(f"Byte 8-11:  {data[8]:02X} {data[9]:02X} {data[10]:02X} {data[11]:02X} = {struct.unpack('<f', data[8:12])[0]:.6f} (float)")
    print(f"Byte 12-15: {data[12]:02X} {data[13]:02X} {data[14]:02X} {data[15]:02X} = {struct.unpack('<f', data[12:16])[0]:.6f} (float)")
    print(f"Byte 16-19: {data[16]:02X} {data[17]:02X} {data[18]:02X} {data[19]:02X} = {struct.unpack('<f', data[16:20])[0]:.6f} (float)")
    print(f"Byte 20-23: {data[20]:02X} {data[21]:02X} {data[22]:02X} {data[23]:02X}")

if __name__ == '__main__':
    if len(sys.argv) > 1:
        # From command line
        hex_string = ' '.join(sys.argv[1:])
    else:
        # Use example from your output
        hex_string = "01 01 00 A1 4F 00 00 00 00 67 21 40 87 00 00 00 00 00 00 00 00 00 00 00"
    
    decode_packet(hex_string)
