#!/usr/bin/env python3
"""
Communication Benchmark Analysis for Bilateral Teleoperation Control Loop

Measures FULL CONTROL LOOP LATENCY:
  Motor A: Sensor → EKF → Control → Send
  Motor B: Receive → PD Control → Torque → EKF → Send Back  
  Motor A: Receive → PD Control → TIMESTAMP (control loop complete)

Usage:
    1. Run communication_benchmark_with_kalman.cpp on both ESP32s
    2. Copy the output from Serial Monitor to a file (e.g., motor1_results.txt)
    3. Run: python analyze_communication_benchmark.py motor1_results.txt

Outputs (saved to 'results_analysis/' folder):
    - Fig1_Control_Loop_Latency_vs_rate.png (Distribution plot)
    - Fig2_Packet_loss_vs_rate.png (Bar chart)
    - Table1_Control_Loop_statistics.csv (Mean, Std Dev, Percentiles)
    - Table2_Burst_loss_statistics.csv (Burst loss breakdown)
    - Summary_Report.txt
"""

import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
import seaborn as sns
import sys
from pathlib import Path
import os

# Set publication-quality plot style
plt.style.use('seaborn-v0_8-paper')
sns.set_palette("husl")
plt.rcParams['figure.dpi'] = 300
plt.rcParams['font.size'] = 10
plt.rcParams['axes.labelsize'] = 11
plt.rcParams['axes.titlesize'] = 12
plt.rcParams['xtick.labelsize'] = 9
plt.rcParams['ytick.labelsize'] = 9
plt.rcParams['legend.fontsize'] = 9

# Output directory
OUTPUT_DIR = None  # Will be set in main()

def load_data(csv_file):
    """Load benchmark CSV data - extract only CSV lines"""
    print(f"Loading data from {csv_file}...")
    
    # Read file and extract CSV data
    csv_lines = []
    
    with open(csv_file, 'r') as f:
        for line in f:
            line = line.strip()
            
            # Skip empty lines, markers, and distribution data
            if not line or line.startswith('---') or line.startswith('rtt_samples'):
                continue
            
            # Include lines that look like CSV data (contain commas)
            if ',' in line:
                csv_lines.append(line)
    
    # Create DataFrame from CSV lines
    from io import StringIO
    csv_data = '\n'.join(csv_lines)
    df = pd.read_csv(StringIO(csv_data))
    
    print(f"Loaded {len(df)} test results")
    print(f"Columns: {df.columns.tolist()}")
    return df

def load_control_loop_distributions(log_file):
    """
    Extract control loop latency distribution samples from log file
    Format: rtt_samples_100Hz:345,389,412,...
    (Note: Still called 'rtt_samples' in logs but represents control loop latency)
    """
    print(f"Extracting control loop latency distributions from {log_file}...")
    latency_data = {}
    
    with open(log_file, 'r') as f:
        for line in f:
            if line.startswith('rtt_samples_'):
                # Parse: rtt_samples_100Hz:345,389,412,...
                parts = line.strip().split(':')
                if len(parts) == 2:
                    freq_str = parts[0].replace('rtt_samples_', '').replace('Hz', '')
                    freq = int(freq_str)
                    
                    # Parse comma-separated latency values (in microseconds)
                    latency_values = [int(x) for x in parts[1].split(',') if x.strip()]
                    latency_data[freq] = latency_values
    
    print(f"Extracted control loop latency distributions for {len(latency_data)} frequencies")
    return latency_data

def generate_control_loop_plot(latency_data, output_file='Fig1_Control_Loop_Latency_vs_rate.png'):
    """
    Generate Figure 1: Violin/Box plot of control loop latency distribution vs transmission rate
    """
    print("Generating Fig1: Control Loop Latency Distribution vs Transmission Rate...")
    
    output_path = os.path.join(OUTPUT_DIR, output_file)
    
    # Prepare data for plotting - filter out empty datasets
    frequencies = sorted(latency_data.keys())
    valid_frequencies = [f for f in frequencies if len(latency_data[f]) > 0]
    
    if not valid_frequencies:
        print("⚠️  No control loop latency data available for plotting")
        return
    
    plot_data = []
    for freq in valid_frequencies:
        for latency in latency_data[freq]:
            plot_data.append({'Frequency (Hz)': freq, 'Control Loop Latency (μs)': latency})
    
    df_plot = pd.DataFrame(plot_data)
    
    # Create figure
    fig, ax = plt.subplots(figsize=(10, 6))
    
    # Violin plot with box plot overlay
    parts = ax.violinplot([latency_data[f] for f in valid_frequencies],
                          positions=range(len(valid_frequencies)),
                          showmeans=True,
                          showmedians=True,
                          widths=0.7)
    
    # Customize violin plot colors
    for pc in parts['bodies']:
        pc.set_facecolor('#8dd3c7')
        pc.set_alpha(0.7)
    
    # Add box plot overlay
    bp = ax.boxplot([latency_data[f] for f in valid_frequencies],
                    positions=range(len(valid_frequencies)),
                    widths=0.3,
                    patch_artist=True,
                    showfliers=False,
                    boxprops=dict(facecolor='white', alpha=0.8),
                    medianprops=dict(color='red', linewidth=2))
    
    # Labels and formatting
    ax.set_xticks(range(len(valid_frequencies)))
    ax.set_xticklabels(valid_frequencies)
    ax.set_xlabel('Transmission Rate (Hz)')
    ax.set_ylabel('Control Loop Latency (μs)')
    ax.set_title('Figure 1: Full Control Loop Latency vs Transmission Rate\n(Sensor → EKF → Control → Network → PD Control → Torque → EKF → Network → PD Control)')
    ax.grid(axis='y', alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(output_path, dpi=300, bbox_inches='tight')
    print(f"✅ Saved: {output_path}")
    
    return fig

def generate_packet_loss_plot(df, output_file='Fig2_Packet_loss_vs_rate.png'):
    """
    Generate Figure 2: Bar chart of packet loss rate vs transmission rate
    """
    print("Generating Fig2: Packet Loss vs Transmission Rate...")
    
    output_path = os.path.join(OUTPUT_DIR, output_file)
    
    # Group by frequency and calculate mean loss rate
    loss_by_freq = df.groupby('frequency_hz')['loss_rate_percent'].agg(['mean', 'std']).reset_index()
    
    # Create figure
    fig, ax = plt.subplots(figsize=(10, 6))
    
    # Bar chart with error bars
    x = np.arange(len(loss_by_freq))
    bars = ax.bar(x, loss_by_freq['mean'], 
                   yerr=loss_by_freq['std'],
                   capsize=5,
                   alpha=0.8,
                   color='#fb8072')
    
    # Add value labels on bars
    for i, bar in enumerate(bars):
        height = bar.get_height()
        ax.text(bar.get_x() + bar.get_width()/2., height,
                f'{height:.2f}%',
                ha='center', va='bottom', fontsize=9)
    
    # Labels and formatting
    ax.set_xticks(x)
    ax.set_xticklabels(loss_by_freq['frequency_hz'])
    ax.set_xlabel('Transmission Rate (Hz)')
    ax.set_ylabel('Packet Loss Rate (%)')
    ax.set_title('Figure 2: Packet Loss Rate vs Transmission Rate')
    ax.grid(axis='y', alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(output_path, dpi=300, bbox_inches='tight')
    print(f"✅ Saved: {output_path}")
    
    return fig

def generate_control_loop_statistics_table(latency_data, output_file='Table1_Control_Loop_statistics.csv'):
    """
    Generate Table 1: Control Loop Latency statistics (mean, std dev, percentiles)
    """
    print("Generating Table1: Control Loop Latency Statistics...")
    
    output_path = os.path.join(OUTPUT_DIR, output_file)
    
    frequencies = sorted(latency_data.keys())
    
    table_data = []
    for freq in frequencies:
        latency_values = np.array(latency_data[freq])
        
        if len(latency_values) == 0:
            continue
        
        table_data.append({
            'Frequency (Hz)': freq,
            'Mean Latency (μs)': np.mean(latency_values),
            'Jitter (Std Dev) (μs)': np.std(latency_values),
            'Min (μs)': np.min(latency_values),
            'P25 (μs)': np.percentile(latency_values, 25),
            'P50 (Median) (μs)': np.median(latency_values),
            'P75 (μs)': np.percentile(latency_values, 75),
            'P95 (μs)': np.percentile(latency_values, 95),
            'P99 (μs)': np.percentile(latency_values, 99),
            'Max (μs)': np.max(latency_values),
            'Samples': len(latency_values)
        })
    
    df_table = pd.DataFrame(table_data)
    df_table.to_csv(output_path, index=False, float_format='%.2f')
    print(f"✅ Saved: {output_path}")
    print("\n📊 Table 1 Preview (Control Loop Latency Statistics):")
    print(df_table.to_string(index=False))
    
    return df_table

def generate_burst_loss_table(df, output_file='Table2_Burst_loss_statistics.csv'):
    """
    Generate Table 2: Burst loss statistics
    """
    print("\nGenerating Table2: Burst Loss Statistics...")    
    output_path = os.path.join(OUTPUT_DIR, output_file)    
    # Group by frequency
    table_data = []
    for freq in sorted(df['frequency_hz'].unique()):
        freq_data = df[df['frequency_hz'] == freq]
        
        table_data.append({
            'Frequency (Hz)': freq,
            'Total Lost': freq_data['packets_lost'].sum(),
            'Burst-2 (pairs)': freq_data['burst_2'].sum(),
            'Burst-3 (triplets)': freq_data['burst_3'].sum(),
            'Burst-4 (quads)': freq_data['burst_4'].sum(),
            'Burst-5+ (5+)': freq_data['burst_5plus'].sum(),
            'Loss Rate (%)': freq_data['loss_rate_percent'].mean()
        })
    
    df_table = pd.DataFrame(table_data)
    df_table.to_csv(output_path, index=False, float_format='%.2f')
    print(f"✅ Saved: {output_path}")
    print("\n📊 Table 2 Preview (Burst Loss Statistics):")
    print(df_table.to_string(index=False))
    
    return df_table

def generate_summary_report(df, latency_data, output_file='Summary_Report.txt'):
    """
    Generate a text summary report for control loop performance
    """
    print("\nGenerating Summary Report...")
    
    output_path = os.path.join(OUTPUT_DIR, output_file)
    
    with open(output_path, 'w', encoding='utf-8') as f:
        f.write("=" * 80 + "\n")
        f.write("Bilateral Teleoperation Control Loop Benchmark Summary\n")
        f.write("=" * 80 + "\n\n")
        
        f.write("Test Configuration:\n")
        f.write(f"  - Test Frequencies: {sorted(df['frequency_hz'].unique())} Hz\n")
        f.write(f"  - Test Duration: {df['duration_sec'].iloc[0]} seconds per frequency\n")
        f.write(f"  - Total Tests: {len(df)}\n")
        f.write(f"  - Motor IDs: {sorted(df['motor_id'].unique())}\n\n")
        
        f.write("Control Loop Flow:\n")
        f.write("  Motor A: Sensor → EKF → Control → Send\n")
        f.write("  Motor B: Receive → PD Control → Torque → EKF → Send Back\n")
        f.write("  Motor A: Receive → PD Control → Timestamp (loop complete)\n\n")
        
        f.write("Key Findings:\n")
        f.write("-" * 80 + "\n\n")
        
        for freq in sorted(df['frequency_hz'].unique()):
            freq_data = df[df['frequency_hz'] == freq]
            latency_values = np.array(latency_data[freq]) if freq in latency_data else []
            
            f.write(f"{freq} Hz Test:\n")
            f.write(f"  Packets Sent: {freq_data['packets_sent'].sum()}\n")
            f.write(f"  Packets Received: {freq_data['packets_received'].sum()}\n")
            f.write(f"  Packets Lost: {freq_data['packets_lost'].sum()}\n")
            f.write(f"  Loss Rate: {freq_data['loss_rate_percent'].mean():.2f}%\n")
            
            if len(latency_values) > 0:
                f.write(f"  Control Loop Latency Mean: {np.mean(latency_values):.1f} μs\n")
                f.write(f"  Control Loop Latency Median: {np.median(latency_values):.1f} μs\n")
                f.write(f"  Jitter (Std Dev): {np.std(latency_values):.1f} μs\n")
                f.write(f"  P95 Latency: {np.percentile(latency_values, 95):.1f} μs\n")
                f.write(f"  P99 Latency: {np.percentile(latency_values, 99):.1f} μs\n")
            
            f.write("\n")
        
        f.write("=" * 80 + "\n")
    
    print(f"✅ Saved: {output_path}")

def main():
    global OUTPUT_DIR
    
    if len(sys.argv) < 2:
        print("Usage: python analyze_communication_benchmark.py <results_file>")
        print("\nThe results file should contain:")
        print("  1. CSV data (lines with comma-separated values)")
        print("  2. RTT distribution data (lines starting with 'rtt_samples_')")
        sys.exit(1)
    
    input_file = sys.argv[1]
    
    if not Path(input_file).exists():
        print(f"Error: File '{input_file}' not found!")
        sys.exit(1)
    
    # Set up output directory
    OUTPUT_DIR = 'results_analysis'
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    print(f"Output directory: {OUTPUT_DIR}/\n")
    
    print("=" * 80)
    print("Communication Benchmark Analysis Tool")
    print("=" * 80 + "\n")
    
    # Load CSV data
    df = load_data(input_file)
    
    # Load control loop latency distributions
    latency_data = load_control_loop_distributions(input_file)
    
    if not latency_data:
        print("\n⚠️  Warning: No control loop latency distribution data found!")
        print("Make sure your input file contains lines like:")
        print("  rtt_samples_100Hz:345,389,412,...")
        print("\nWill generate plots with limited data only.")
    
    # Generate figures
    if latency_data:
        generate_control_loop_plot(latency_data)
    
    generate_packet_loss_plot(df)
    
    # Generate tables
    if latency_data:
        generate_control_loop_statistics_table(latency_data)
    
    generate_burst_loss_table(df)
    
    # Generate summary report
    generate_summary_report(df, latency_data)
    
    print("\n" + "=" * 80)
    print("✅ Analysis Complete!")
    print("=" * 80)
    print(f"\nGenerated files in '{OUTPUT_DIR}/' folder:")
    print("  - Fig1_Control_Loop_Latency_vs_rate.png")
    print("  - Fig2_Packet_loss_vs_rate.png")
    print("  - Table1_Control_Loop_statistics.csv")
    print("  - Table2_Burst_loss_statistics.csv")
    print("  - Summary_Report.txt")
    print("\n📊 Control Loop Measured:")
    print("  Motor A: Sensor → EKF → Control → Send")
    print("  Motor B: Receive → PD Control → Torque → EKF → Send Back")
    print("  Motor A: Receive → PD Control → Timestamp (full loop)")
    print("\nThese files are ready for inclusion in your research paper.")

if __name__ == '__main__':
    main()
