#!/usr/bin/env python3
"""
Performance Comparison Script
Runs both Python ESPythoNOW and C implementations side-by-side
Measures latency improvement for research paper data
"""

import subprocess
import sys
import time
import os
import json
from datetime import datetime

def run_test(command, duration=60, test_name="Test"):
    """Run a test for specified duration and capture metrics"""
    print(f"\n{'='*70}")
    print(f"Running: {test_name}")
    print(f"Command: {command}")
    print(f"Duration: {duration} seconds")
    print(f"{'='*70}\n")
    
    start_time = time.time()
    
    try:
        # Start process
        proc = subprocess.Popen(command, shell=True, stdout=subprocess.PIPE, 
                               stderr=subprocess.STDOUT, text=True)
        
        # Monitor output
        latencies = []
        packet_counts = []
        
        for line in proc.stdout:
            print(line, end='')
            
            # Parse latency from output
            # Looking for patterns like "Delay: 5.12ms" or "Latency: 12.34ms"
            if 'Delay:' in line or 'Latency:' in line:
                try:
                    parts = line.split()
                    for i, part in enumerate(parts):
                        if part in ['Delay:', 'Latency:']:
                            lat_str = parts[i+1].replace('ms', '').replace('us', '')
                            latency = float(lat_str)
                            # Convert us to ms if needed
                            if 'us' in parts[i+1]:
                                latency /= 1000.0
                            latencies.append(latency)
                except:
                    pass
            
            # Parse packet count
            if 'RX:' in line:
                try:
                    parts = line.split()
                    rx_idx = parts.index('RX:')
                    rx_count = int(parts[rx_idx+1])
                    packet_counts.append(rx_count)
                except:
                    pass
            
            # Check if time elapsed
            if time.time() - start_time >= duration:
                print(f"\n⏱️  {duration} seconds elapsed, stopping test...")
                proc.terminate()
                break
        
        # Wait for process to finish
        proc.wait(timeout=5)
        
    except KeyboardInterrupt:
        print("\n⚠️  Test interrupted by user")
        proc.terminate()
        proc.wait()
    except Exception as e:
        print(f"\n❌ Test failed: {e}")
        return None
    
    # Calculate statistics
    if latencies:
        result = {
            'test_name': test_name,
            'latency_mean_ms': sum(latencies) / len(latencies),
            'latency_min_ms': min(latencies),
            'latency_max_ms': max(latencies),
            'latency_samples': len(latencies),
            'packets_received': packet_counts[-1] if packet_counts else 0,
            'duration_s': time.time() - start_time
        }
        
        print(f"\n📊 Results:")
        print(f"   Mean latency: {result['latency_mean_ms']:.2f} ms")
        print(f"   Min latency:  {result['latency_min_ms']:.2f} ms")
        print(f"   Max latency:  {result['latency_max_ms']:.2f} ms")
        print(f"   Packets RX:   {result['packets_received']}")
        print(f"   Duration:     {result['duration_s']:.1f} s")
        
        return result
    else:
        print("⚠️  No latency data captured")
        return None

def main():
    if len(sys.argv) != 2:
        print("Usage: sudo python3 compare_performance.py <interface>")
        print("Example: sudo python3 compare_performance.py wlp1s0")
        print("\nNote: Uses BROADCAST mode - all ESP32s receive commands")
        sys.exit(1)
    
    interface = sys.argv[1]
    
    # Check if running as root
    if os.geteuid() != 0:
        print("❌ This script must be run with sudo (raw sockets require root)")
        sys.exit(1)
    
    print("="*70)
    print("ESP-NOW Performance Comparison")
    print("="*70)
    print(f"Interface: {interface}")
    print(f"Mode: BROADCAST (FF:FF:FF:FF:FF:FF)")
    print(f"Test duration: 60 seconds each")
    print("="*70)
    
    results = {}
    
    # Test 1: C Implementation (Fast)
    print("\n🚀 TEST 1: Fast C Implementation")
    print("   Expected latency: ~5ms")
    
    c_cmd = f"python3 monitor_fast_c.py {interface}"
    c_result = run_test(c_cmd, duration=60, test_name="C_Fast")
    
    if c_result:
        results['c_fast'] = c_result
    
    print("\n⏸️  Pausing 5 seconds between tests...")
    time.sleep(5)
    
    # Test 2: Python Implementation (Original)
    print("\n🐍 TEST 2: Python ESPythoNOW Implementation")
    print("   Expected latency: ~12ms")
    
    python_cmd = f"python3 monitor_with_metrics.py {interface}"
    python_result = run_test(python_cmd, duration=60, test_name="Python_ESPythoNOW")
    
    if python_result:
        results['python_espythonow'] = python_result
    
    # Summary
    print("\n" + "="*70)
    print("COMPARISON SUMMARY")
    print("="*70)
    
    if 'c_fast' in results and 'python_espythonow' in results:
        c_lat = results['c_fast']['latency_mean_ms']
        py_lat = results['python_espythonow']['latency_mean_ms']
        improvement = ((py_lat - c_lat) / py_lat) * 100
        speedup = py_lat / c_lat
        
        print(f"\nLatency Comparison:")
        print(f"  Python ESPythoNOW: {py_lat:.2f} ms")
        print(f"  C Fast:            {c_lat:.2f} ms")
        print(f"  Improvement:       {improvement:.1f}% faster")
        print(f"  Speedup:           {speedup:.2f}x")
        
        print(f"\nPacket Reception:")
        print(f"  Python: {results['python_espythonow']['packets_received']} packets")
        print(f"  C Fast: {results['c_fast']['packets_received']} packets")
        
        # Save results
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        filename = f"performance_comparison_{timestamp}.json"
        
        with open(filename, 'w') as f:
            json.dump(results, f, indent=2)
        
        print(f"\n📁 Results saved to: {filename}")
        
        # Research paper data
        print("\n" + "="*70)
        print("FOR RESEARCH PAPER")
        print("="*70)
        print(f"\nFigure 3 Data (Latency Comparison):")
        print(f"  Baseline (Python):   {py_lat:.2f} ± {results['python_espythonow']['latency_max_ms'] - results['python_espythonow']['latency_min_ms']:.2f} ms")
        print(f"  Optimized (C):       {c_lat:.2f} ± {results['c_fast']['latency_max_ms'] - results['c_fast']['latency_min_ms']:.2f} ms")
        print(f"  Performance gain:    {speedup:.2f}x faster ({improvement:.1f}% reduction)")
        
        print(f"\nKey Finding:")
        print(f"  Raw socket implementation achieved {speedup:.2f}x lower latency")
        print(f"  compared to Python Scapy-based packet handling, enabling")
        print(f"  higher control frequencies for bilateral teleoperation.")
        
    else:
        print("⚠️  Incomplete results - check test outputs above")
    
    print("\n" + "="*70)
    print("Comparison complete!")
    print("="*70)

if __name__ == '__main__':
    main()
