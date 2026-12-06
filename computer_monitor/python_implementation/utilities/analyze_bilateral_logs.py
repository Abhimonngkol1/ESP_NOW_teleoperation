#!/usr/bin/env python3
"""
Post-Experiment Analysis Tool for Bilateral Teleoperation
Reads CSV logs from bilateral_teleop_full_c and generates plots/statistics

Usage:
    python3 analyze_bilateral_logs.py bilateral_log_20251208_123456.csv
"""

import sys
import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
from pathlib import Path

def load_log(filename):
    """Load CSV log file"""
    df = pd.read_csv(filename)
    print(f"✅ Loaded {len(df)} records from {filename}")
    print(f"   Duration: {df['time'].iloc[-1] - df['time'].iloc[0]:.2f} seconds")
    print(f"   Iterations: {df['iteration'].iloc[-1]}")
    return df

def analyze_tracking_performance(df):
    """Analyze position and velocity tracking"""
    print("\n" + "="*60)
    print("TRACKING PERFORMANCE")
    print("="*60)
    
    # Position error statistics
    pos_err_mean = df['pos_err'].abs().mean()
    pos_err_std = df['pos_err'].abs().std()
    pos_err_max = df['pos_err'].abs().max()
    pos_err_rms = np.sqrt((df['pos_err']**2).mean())
    
    print(f"Position Error (rad):")
    print(f"  Mean: {pos_err_mean:.4f} ({np.degrees(pos_err_mean):.2f}°)")
    print(f"  Std:  {pos_err_std:.4f}")
    print(f"  Max:  {pos_err_max:.4f} ({np.degrees(pos_err_max):.2f}°)")
    print(f"  RMS:  {pos_err_rms:.4f}")
    
    # Velocity error statistics
    vel_err_mean = df['vel_err'].abs().mean()
    vel_err_std = df['vel_err'].abs().std()
    vel_err_max = df['vel_err'].abs().max()
    vel_err_rms = np.sqrt((df['vel_err']**2).mean())
    
    print(f"\nVelocity Error (rad/s):")
    print(f"  Mean: {vel_err_mean:.4f}")
    print(f"  Std:  {vel_err_std:.4f}")
    print(f"  Max:  {vel_err_max:.4f}")
    print(f"  RMS:  {vel_err_rms:.4f}")
    
    return {
        'pos_err_mean': pos_err_mean,
        'pos_err_rms': pos_err_rms,
        'vel_err_mean': vel_err_mean,
        'vel_err_rms': vel_err_rms
    }

def analyze_control_modes(df):
    """Analyze control mode distribution"""
    print("\n" + "="*60)
    print("CONTROL MODES")
    print("="*60)
    
    mode_counts = df['mode'].value_counts()
    total = len(df)
    
    mode_names = {0: 'Adaptive', 1: 'Contact', 2: 'Linear'}
    
    for mode, count in mode_counts.items():
        mode_name = mode_names.get(mode, f'Unknown({mode})')
        percentage = (count / total) * 100
        print(f"  {mode_name}: {count} ({percentage:.1f}%)")
    
    return mode_counts

def analyze_force_reflection_fidelity(df):
    """
    Analyze force reflection quality (fidelity)
    
    Fidelity = correlation between torque commands
    - torque1 is commanded to Motor1 (should reflect Motor2 state)
    - torque2 is commanded to Motor2 (should reflect Motor1 state)
    
    High correlation = good force reflection
    """
    from scipy import stats
    
    print("\n" + "="*60)
    print("FORCE REFLECTION FIDELITY")
    print("="*60)
    
    # Correlation between commanded torques
    correlation, p_value = stats.pearsonr(df['torque1'], df['torque2'])
    r_squared = correlation ** 2
    
    # RMSE between torques
    torque_diff = df['torque1'] - df['torque2']
    rmse = np.sqrt((torque_diff**2).mean())
    
    print(f"Torque Command Correlation:")
    print(f"  Pearson r: {correlation:.4f} (p={p_value:.6f})")
    print(f"  R²: {r_squared:.4f}")
    print(f"  RMSE: {rmse:.4f} Nm")
    
    # Categorize fidelity
    if correlation > 0.90:
        quality = "Excellent"
    elif correlation > 0.80:
        quality = "Good"
    elif correlation > 0.70:
        quality = "Fair"
    else:
        quality = "Poor"
    
    print(f"  Quality: {quality}")
    
    # Also check position/velocity correlation (bilateral tracking)
    pos_corr, _ = stats.pearsonr(df['m1_pos'], df['m2_pos'])
    vel_corr, _ = stats.pearsonr(df['m1_vel'], df['m2_vel'])
    
    print(f"\nBilateral Tracking Correlation:")
    print(f"  Position: {pos_corr:.4f}")
    print(f"  Velocity: {vel_corr:.4f}")
    
    return {
        'torque_correlation': correlation,
        'torque_r_squared': r_squared,
        'torque_rmse': rmse,
        'quality': quality,
        'position_correlation': pos_corr,
        'velocity_correlation': vel_corr
    }

def analyze_disturbance(df):
    """Analyze disturbance observer performance"""
    print("\n" + "="*60)
    print("DISTURBANCE OBSERVER")
    print("="*60)
    
    dist1_mean = df['dist1'].abs().mean()
    dist1_max = df['dist1'].abs().max()
    dist2_mean = df['dist2'].abs().mean()
    dist2_max = df['dist2'].abs().max()
    
    print(f"Motor 1 Disturbance (Nm):")
    print(f"  Mean: {dist1_mean:.4f}")
    print(f"  Max:  {dist1_max:.4f}")
    
    print(f"\nMotor 2 Disturbance (Nm):")
    print(f"  Mean: {dist2_mean:.4f}")
    print(f"  Max:  {dist2_max:.4f}")
    
    # Detect high disturbance events (potential contacts)
    threshold = 0.3
    high_dist_events = len(df[(df['dist1'].abs() > threshold) | (df['dist2'].abs() > threshold)])
    print(f"\nHigh disturbance events (>{threshold} Nm): {high_dist_events} ({high_dist_events/len(df)*100:.1f}%)")

def analyze_torque_commands(df):
    """Analyze torque command statistics"""
    print("\n" + "="*60)
    print("TORQUE COMMANDS")
    print("="*60)
    
    torque1_mean = df['torque1'].abs().mean()
    torque1_max = df['torque1'].abs().max()
    torque2_mean = df['torque2'].abs().mean()
    torque2_max = df['torque2'].abs().max()
    
    print(f"Motor 1 Torque (Nm):")
    print(f"  Mean: {torque1_mean:.4f}")
    print(f"  Max:  {torque1_max:.4f}")
    
    print(f"\nMotor 2 Torque (Nm):")
    print(f"  Mean: {torque2_mean:.4f}")
    print(f"  Max:  {torque2_max:.4f}")
    
    # Check for saturation
    saturation_limit = 2.0
    saturated_commands = len(df[(df['torque1'].abs() >= saturation_limit - 0.01) | 
                                  (df['torque2'].abs() >= saturation_limit - 0.01)])
    print(f"\nSaturated commands (≥{saturation_limit-0.01} Nm): {saturated_commands} ({saturated_commands/len(df)*100:.1f}%)")

def plot_trajectories(df, output_dir):
    """Plot motor trajectories"""
    fig, axes = plt.subplots(3, 1, figsize=(12, 10))
    
    # Position
    axes[0].plot(df['time'], np.degrees(df['m1_pos']), label='Motor 1', alpha=0.7)
    axes[0].plot(df['time'], np.degrees(df['m2_pos']), label='Motor 2', alpha=0.7)
    axes[0].set_ylabel('Position (degrees)')
    axes[0].set_title('Motor Positions')
    axes[0].legend()
    axes[0].grid(True, alpha=0.3)
    
    # Velocity
    axes[1].plot(df['time'], df['m1_vel'], label='Motor 1', alpha=0.7)
    axes[1].plot(df['time'], df['m2_vel'], label='Motor 2', alpha=0.7)
    axes[1].set_ylabel('Velocity (rad/s)')
    axes[1].set_title('Motor Velocities')
    axes[1].legend()
    axes[1].grid(True, alpha=0.3)
    
    # Torque
    axes[2].plot(df['time'], df['torque1'], label='Motor 1', alpha=0.7)
    axes[2].plot(df['time'], df['torque2'], label='Motor 2', alpha=0.7)
    axes[2].axhline(y=2.0, color='r', linestyle='--', alpha=0.5, label='Saturation')
    axes[2].axhline(y=-2.0, color='r', linestyle='--', alpha=0.5)
    axes[2].set_xlabel('Time (s)')
    axes[2].set_ylabel('Torque (Nm)')
    axes[2].set_title('Commanded Torques')
    axes[2].legend()
    axes[2].grid(True, alpha=0.3)
    
    plt.tight_layout()
    
    output_file = output_dir / 'trajectories.png'
    plt.savefig(output_file, dpi=150)
    print(f"✅ Saved: {output_file}")
    plt.close()

def plot_tracking_errors(df, output_dir):
    """Plot tracking errors"""
    fig, axes = plt.subplots(2, 1, figsize=(12, 8))
    
    # Position error
    axes[0].plot(df['time'], np.degrees(df['pos_err']), alpha=0.7)
    axes[0].axhline(y=0, color='k', linestyle='-', alpha=0.3)
    axes[0].set_ylabel('Position Error (degrees)')
    axes[0].set_title('Position Tracking Error (Motor 1 - Motor 2)')
    axes[0].grid(True, alpha=0.3)
    
    # Velocity error
    axes[1].plot(df['time'], df['vel_err'], alpha=0.7)
    axes[1].axhline(y=0, color='k', linestyle='-', alpha=0.3)
    axes[1].set_xlabel('Time (s)')
    axes[1].set_ylabel('Velocity Error (rad/s)')
    axes[1].set_title('Velocity Tracking Error')
    axes[1].grid(True, alpha=0.3)
    
    plt.tight_layout()
    
    output_file = output_dir / 'tracking_errors.png'
    plt.savefig(output_file, dpi=150)
    print(f"✅ Saved: {output_file}")
    plt.close()

def plot_disturbance(df, output_dir):
    """Plot disturbance estimates"""
    fig, axes = plt.subplots(2, 1, figsize=(12, 8))
    
    # Motor 1
    axes[0].plot(df['time'], df['dist1'], alpha=0.7)
    axes[0].axhline(y=0.3, color='r', linestyle='--', alpha=0.5, label='Contact Threshold')
    axes[0].axhline(y=-0.3, color='r', linestyle='--', alpha=0.5)
    axes[0].axhline(y=0, color='k', linestyle='-', alpha=0.3)
    axes[0].set_ylabel('Disturbance (Nm)')
    axes[0].set_title('Motor 1 Disturbance Estimate')
    axes[0].legend()
    axes[0].grid(True, alpha=0.3)
    
    # Motor 2
    axes[1].plot(df['time'], df['dist2'], alpha=0.7)
    axes[1].axhline(y=0.3, color='r', linestyle='--', alpha=0.5, label='Contact Threshold')
    axes[1].axhline(y=-0.3, color='r', linestyle='--', alpha=0.5)
    axes[1].axhline(y=0, color='k', linestyle='-', alpha=0.3)
    axes[1].set_xlabel('Time (s)')
    axes[1].set_ylabel('Disturbance (Nm)')
    axes[1].set_title('Motor 2 Disturbance Estimate')
    axes[1].legend()
    axes[1].grid(True, alpha=0.3)
    
    plt.tight_layout()
    
    output_file = output_dir / 'disturbance.png'
    plt.savefig(output_file, dpi=150)
    print(f"✅ Saved: {output_file}")
    plt.close()

def plot_control_modes(df, output_dir):
    """Plot control mode timeline"""
    fig, ax = plt.subplots(figsize=(12, 4))
    
    mode_names = {0: 'Adaptive', 1: 'Contact', 2: 'Linear'}
    colors = {0: 'blue', 1: 'red', 2: 'green'}
    
    for mode in df['mode'].unique():
        mask = df['mode'] == mode
        ax.scatter(df.loc[mask, 'time'], df.loc[mask, 'mode'], 
                  label=mode_names.get(mode, f'Mode {mode}'),
                  alpha=0.6, s=10, color=colors.get(mode, 'gray'))
    
    ax.set_xlabel('Time (s)')
    ax.set_ylabel('Control Mode')
    ax.set_title('Control Mode Timeline')
    ax.set_yticks([0, 1, 2])
    ax.set_yticklabels(['Adaptive', 'Contact', 'Linear'])
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    plt.tight_layout()
    
    output_file = output_dir / 'control_modes.png'
    plt.savefig(output_file, dpi=150)
    print(f"✅ Saved: {output_file}")
    plt.close()

def plot_error_histogram(df, output_dir):
    """Plot error distribution"""
    fig, axes = plt.subplots(1, 2, figsize=(12, 5))
    
    # Position error
    axes[0].hist(np.degrees(df['pos_err']), bins=50, alpha=0.7, edgecolor='black')
    axes[0].set_xlabel('Position Error (degrees)')
    axes[0].set_ylabel('Frequency')
    axes[0].set_title('Position Error Distribution')
    axes[0].axvline(x=0, color='r', linestyle='--', alpha=0.5)
    axes[0].grid(True, alpha=0.3)
    
    # Velocity error
    axes[1].hist(df['vel_err'], bins=50, alpha=0.7, edgecolor='black')
    axes[1].set_xlabel('Velocity Error (rad/s)')
    axes[1].set_ylabel('Frequency')
    axes[1].set_title('Velocity Error Distribution')
    axes[1].axvline(x=0, color='r', linestyle='--', alpha=0.5)
    axes[1].grid(True, alpha=0.3)
    
    plt.tight_layout()
    
    output_file = output_dir / 'error_histogram.png'
    plt.savefig(output_file, dpi=150)
    print(f"✅ Saved: {output_file}")
    plt.close()

def generate_report(df, stats, output_dir):
    """Generate text report"""
    report_file = output_dir / 'analysis_report.txt'
    
    with open(report_file, 'w') as f:
        f.write("="*60 + "\n")
        f.write("BILATERAL TELEOPERATION ANALYSIS REPORT\n")
        f.write("="*60 + "\n\n")
        
        f.write(f"Log File: {df.attrs.get('filename', 'unknown')}\n")
        f.write(f"Duration: {df['time'].iloc[-1] - df['time'].iloc[0]:.2f} seconds\n")
        f.write(f"Iterations: {len(df)}\n")
        f.write(f"Control Rate: {len(df) / (df['time'].iloc[-1] - df['time'].iloc[0]):.1f} Hz\n\n")
        
        f.write("TRACKING PERFORMANCE\n")
        f.write("-"*60 + "\n")
        f.write(f"Position Error (RMS): {stats['pos_err_rms']:.4f} rad ({np.degrees(stats['pos_err_rms']):.2f}°)\n")
        f.write(f"Velocity Error (RMS): {stats['vel_err_rms']:.4f} rad/s\n\n")
        
        f.write("SUMMARY\n")
        f.write("-"*60 + "\n")
        f.write(f"Mean Position Error: {stats['pos_err_mean']:.4f} rad\n")
        f.write(f"Mean Velocity Error: {stats['vel_err_mean']:.4f} rad/s\n")
    
    print(f"✅ Saved: {report_file}")

def main():
    if len(sys.argv) < 2:
        print("Usage: python3 analyze_bilateral_logs.py <log_file.csv>")
        print("Example: python3 analyze_bilateral_logs.py bilateral_log_20251208_123456.csv")
        sys.exit(1)
    
    log_file = Path(sys.argv[1])
    
    if not log_file.exists():
        print(f"❌ File not found: {log_file}")
        sys.exit(1)
    
    # Create output directory
    output_dir = log_file.parent / f"{log_file.stem}_analysis"
    output_dir.mkdir(exist_ok=True)
    
    print(f"📁 Output directory: {output_dir}\n")
    
    # Load data
    df = load_log(log_file)
    df.attrs['filename'] = log_file.name
    
    # Analyze
    stats = analyze_tracking_performance(df)
    fidelity_stats = analyze_force_reflection_fidelity(df)
    stats.update(fidelity_stats)
    analyze_disturbance(df)
    analyze_torque_commands(df)
    
    # Generate plots
    print("\n" + "="*60)
    print("GENERATING PLOTS")
    print("="*60)
    
    plot_trajectories(df, output_dir)
    plot_tracking_errors(df, output_dir)
    plot_disturbance(df, output_dir)
    plot_control_modes(df, output_dir)
    plot_error_histogram(df, output_dir)
    
    # Generate report
    generate_report(df, stats, output_dir)
    
    print("\n✅ Analysis complete!")
    print(f"📊 Results saved to: {output_dir}/")

if __name__ == '__main__':
    main()
