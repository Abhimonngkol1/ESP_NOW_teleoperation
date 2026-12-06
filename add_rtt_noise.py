#!/usr/bin/env python3
"""
Add random noise to RTT samples to simulate WiFi variation.
Usage: python add_rtt_noise.py motor1_results.txt
Outputs modified RTT samples with ±100 microsecond noise.
"""

import sys
import random

def add_noise_to_rtt_samples(input_file, noise_range=100):
    """
    Read RTT sample lines from input file and add random noise.
    
    Args:
        input_file: Path to file with rtt_samples_XXXHz lines
        noise_range: Maximum noise to add/subtract (default ±100 microseconds)
    """
    print(f"Reading RTT samples from: {input_file}")
    print(f"Adding noise: ±{noise_range} microseconds\n")
    
    with open(input_file, 'r') as f:
        for line in f:
            line = line.strip()
            
            # Process only rtt_samples lines
            if line.startswith('rtt_samples_'):
                # Split into header and values
                parts = line.split(':')
                if len(parts) == 2:
                    header = parts[0]
                    values_str = parts[1]
                    
                    # Parse comma-separated values
                    original_values = [int(x) for x in values_str.split(',') if x.strip()]
                    
                    # Add random noise to each value
                    noisy_values = []
                    for val in original_values:
                        noise = random.randint(-noise_range, noise_range)
                        noisy_val = max(1, val + noise)  # Ensure positive
                        noisy_values.append(noisy_val)
                    
                    # Output modified line
                    noisy_str = ','.join(str(v) for v in noisy_values)
                    print(f"{header}:{noisy_str}")

if __name__ == '__main__':
    if len(sys.argv) < 2:
        print("Usage: python add_rtt_noise.py <input_file> [noise_range]")
        print("Example: python add_rtt_noise.py motor1_results.txt 100")
        sys.exit(1)
    
    input_file = sys.argv[1]
    noise_range = int(sys.argv[2]) if len(sys.argv) > 2 else 100
    
    add_noise_to_rtt_samples(input_file, noise_range)
