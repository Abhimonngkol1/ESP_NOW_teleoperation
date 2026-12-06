#!/usr/bin/env python3
"""
Automatically capture ESP32 benchmark data from serial port and save to CSV file
Usage: python capture_benchmark_data.py COM3 motor1_results.txt
"""

import sys
import time
import threading
from pathlib import Path

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    print("ERROR: pyserial is not installed!")
    print("Please install it with: pip install pyserial")
    sys.exit(1)

# For Windows keyboard input
if sys.platform == 'win32':
    import msvcrt
else:
    import termios
    import tty

def keyboard_input_thread(ser):
    """Thread to forward keyboard input to ESP32"""
    while True:
        try:
            if sys.platform == 'win32':
                if msvcrt.kbhit():
                    key = msvcrt.getch()
                    ser.write(key)
            else:
                import select
                if select.select([sys.stdin], [], [], 0)[0]:
                    key = sys.stdin.read(1)
                    ser.write(key.encode())
            time.sleep(0.01)
        except:
            break

def capture_serial_data(port, baudrate=115200, output_file='benchmark_results.txt'):
    """
    Monitor serial port and automatically save data between markers
    """
    print(f"Connecting to {port} at {baudrate} baud...")
    
    try:
        ser = serial.Serial(port, baudrate, timeout=0.1)
        time.sleep(2)  # Wait for connection to stabilize
        print(f"Connected!")
        print("Press 's' to start the benchmark")
        print("Press Ctrl+C to stop\n")
        
        # Start keyboard input thread
        kbd_thread = threading.Thread(target=keyboard_input_thread, args=(ser,), daemon=True)
        kbd_thread.start()
        
        in_csv_section = False
        csv_data = []
        distribution_data = []
        
        while True:
            try:
                line = ser.readline().decode('utf-8', errors='ignore').strip()
                
                if not line:
                    continue
                
                # Print all lines for monitoring
                print(line)
                
                # Detect start of CSV data section
                if '--- CSV DATA START ---' in line:
                    in_csv_section = True
                    csv_data = []
                    distribution_data = []
                    print("\n>>> ✓ STARTED CAPTURING DATA <<<\n")
                    continue
                
                # Detect end of CSV data section - SAVE NOW
                if '--- CSV DATA END ---' in line:
                    in_csv_section = False
                    
                    print(f"\n>>> ✓ DETECTED END MARKER - Saving now... <<<")
                    print(f"    CSV lines captured: {len(csv_data)}")
                    print(f"    Distribution lines captured: {len(distribution_data)}")
                    
                    # Save everything to file
                    with open(output_file, 'w', encoding='utf-8') as f:
                        f.write('\n'.join(csv_data))
                        f.write('\n')
                        f.write('\n'.join(distribution_data))
                    
                    print(f"\n>>> ✓ SAVED to {output_file} <<<\n")
                    print(f">>> Analyze with: python computer_monitor\\analyze_communication_benchmark.py {output_file} <<<\n")
                    continue
                
                # If we're in the CSV section, capture everything
                if in_csv_section:
                    # Capture RTT/arrival interval distribution lines
                    if line.startswith('rtt_samples_') or line.startswith('arrival_samples_'):
                        distribution_data.append(line)
                        print(f"  [DEBUG] Captured distribution line (total: {len(distribution_data)})")
                    # Capture CSV header and data lines (skip markers, summary lines, and empty lines)
                    elif (not line.startswith('---') and 
                          not line.startswith('===') and
                          not line.startswith('RESULTS:') and
                          not line.startswith('Packets:') and
                          not line.startswith('Arrival') and
                          not line.startswith('Jitter:') and
                          not line.startswith('Burst') and
                          not line.startswith('✅') and
                          not line.startswith('[TEST') and
                          not line.startswith('▶️') and
                          not line.startswith('[') and
                          ',' in line and
                          (line[0].isdigit() or line.startswith('motor_id'))):  # CSV header or data lines
                        csv_data.append(line)
                        print(f"  [DEBUG] Captured CSV line (total: {len(csv_data)})")
                
            except KeyboardInterrupt:
                print("\n\nStopping capture...")
                break
            except Exception as e:
                print(f"Error reading line: {e}")
                continue
        
        ser.close()
        print(f"\nClosed connection to {port}")
        
    except serial.SerialException as e:
        print(f"Error: Could not open serial port {port}")
        print(f"Details: {e}")
        print("\nAvailable ports:")
        for p in serial.tools.list_ports.comports():
            print(f"  - {p.device}: {p.description}")
        sys.exit(1)
    except Exception as e:
        print(f"Unexpected error: {e}")
        sys.exit(1)

def main():
    if len(sys.argv) < 3:
        print("Usage: python capture_benchmark_data.py <serial_port> <output_file>")
        print("\nExamples:")
        print("  Windows: python capture_benchmark_data.py COM3 motor1_results.txt")
        print("  Linux:   python capture_benchmark_data.py /dev/ttyUSB0 motor1_results.txt")
        print("  Mac:     python capture_benchmark_data.py /dev/cu.usbserial-0001 motor1_results.txt")
        print("\nYou need to run this twice (once for each ESP32):")
        print("  Terminal 1: python capture_benchmark_data.py COM3 motor1_results.txt")
        print("  Terminal 2: python capture_benchmark_data.py COM4 motor2_results.txt")
        sys.exit(1)
    
    port = sys.argv[1]
    output_file = sys.argv[2]
    
    capture_serial_data(port, output_file=output_file)

if __name__ == '__main__':
    main()
