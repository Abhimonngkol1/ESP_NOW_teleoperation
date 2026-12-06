#!/usr/bin/env python3
"""
Auto-capture serial data from ESP32 benchmark tests
Saves output to a timestamped file for analysis

Usage:
    python capture_serial_data.py COM3        # Windows
    python capture_serial_data.py /dev/ttyUSB0  # Linux
"""

import serial
import sys
import time
from datetime import datetime

def capture_serial(port, baudrate=115200, output_file=None):
    """
    Capture serial output from ESP32 and save to file
    """
    if output_file is None:
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        output_file = f"benchmark_results_{timestamp}.txt"
    
    print(f"Opening serial port: {port} @ {baudrate} baud")
    print(f"Output file: {output_file}")
    print("Press Ctrl+C to stop capturing")
    print("-" * 60)
    
    try:
        ser = serial.Serial(port, baudrate, timeout=1)
        time.sleep(2)  # Wait for connection
        
        print("\n✅ Connected! Press 's' to start ESP32 benchmark")
        print("   (Type commands and press Enter to send to ESP32)")
        print("-" * 60 + "\n")
        
        with open(output_file, 'w', encoding='utf-8') as f:
            import select
            import sys
            
            while True:
                # Check for serial data from ESP32
                if ser.in_waiting:
                    line = ser.readline().decode('utf-8', errors='replace').strip()
                    
                    # Print to console
                    print(line)
                    
                    # Write to file
                    f.write(line + '\n')
                    f.flush()  # Ensure data is written immediately
                    
                    # Auto-stop after test completion
                    if "ALL TESTS COMPLETED" in line:
                        print("\n" + "=" * 60)
                        print("✅ Test completed! Data saved to:", output_file)
                        print("=" * 60)
                        time.sleep(2)  # Capture a bit more data
                        break
                
                # Check for keyboard input (non-blocking on Windows)
                if sys.platform == 'win32':
                    import msvcrt
                    if msvcrt.kbhit():
                        char = msvcrt.getch().decode('utf-8', errors='ignore')
                        if char == '\r':  # Enter key
                            ser.write(b'\n')
                            ser.flush()
                            print()  # Newline after Enter
                        else:
                            ser.write(char.encode('utf-8'))
                            ser.flush()
                            print(char, end='', flush=True)
                else:
                    # Unix/Linux - use select
                    if select.select([sys.stdin], [], [], 0)[0]:
                        char = sys.stdin.read(1)
                        ser.write(char.encode('utf-8'))
                        ser.flush()
                
                time.sleep(0.01)
    
    except serial.SerialException as e:
        print(f"Error opening serial port: {e}")
        print("\nAvailable ports:")
        from serial.tools import list_ports
        ports = list_ports.comports()
        for p in ports:
            print(f"  - {p.device}: {p.description}")
        sys.exit(1)
    
    except KeyboardInterrupt:
        print("\n\nCapture stopped by user")
        print(f"Data saved to: {output_file}")
    
    finally:
        if 'ser' in locals() and ser.is_open:
            ser.close()

def main():
    if len(sys.argv) < 2:
        print("Usage: python capture_serial_data.py <COM_PORT> [output_file]")
        print("\nExamples:")
        print("  Windows: python capture_serial_data.py COM3")
        print("  Linux:   python capture_serial_data.py /dev/ttyUSB0")
        print("\nAvailable ports:")
        
        from serial.tools import list_ports
        ports = list_ports.comports()
        for p in ports:
            print(f"  - {p.device}: {p.description}")
        
        sys.exit(1)
    
    port = sys.argv[1]
    output_file = sys.argv[2] if len(sys.argv) > 2 else None
    
    capture_serial(port, output_file=output_file)

if __name__ == '__main__':
    main()
