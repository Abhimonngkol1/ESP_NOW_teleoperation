#!/usr/bin/env python3
"""
Control Rate Trade-off Analysis for Bilateral Teleoperation

Analyzes the trade-off between control loop frequency, packet loss, and system performance.
Tests question: What is the optimal control rate balancing transparency vs stability?

Higher rate → More transparent (faster response) BUT more packet loss → less stable
Lower rate  → More stable (less packet loss) BUT slower response → less transparent

Usage:
    # Run experiments at different rates (100, 250, 500, 750, 1000 Hz)
    # Then analyze:
    python3 analyze_control_rate_tradeoff.py --logdir ./logs/control_rate_sweep/
    
Expected log naming: bilateral_log_<rate>hz_*.csv
Example: bilateral_log_500hz_20251215_143022.csv
"""

import sys
import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
from pathlib import Path
import argparse
from scipy import signal
from scipy.fft import fft, fftfreq


def parse_control_rate_from_filename(filename):
    """Extract control rate from filename like 'bilateral_log_500hz_*.csv'"""
    import re
    match = re.search(r'(\d+)hz', filename.lower())
    if match:
        return int(match.group(1))
    return None


def compute_packet_loss_rate(df):
    """
    Compute packet loss rate from stale packet counts
    packets_stale = number of control cycles using predicted (not fresh) data
    """
    if 'packets_stale' not in df.columns:
        return None
    
    total_cycles = len(df)
    total_stale = df['packets_stale'].iloc[-1]  # Cumulative counter
    loss_rate = (total_stale / total_cycles) * 100 if total_cycles > 0 else 0
    return loss_rate


def compute_transparency_metrics(df, control_rate):
    """
    Transparency = how well follower tracks leader (response speed, accuracy)
    
    Metrics:
    1. Tracking bandwidth (Hz) - frequency at which tracking degrades
    2. Response time (ms) - time to reach 63% of step response
    3. Position RMS error (rad)
    4. Velocity correlation (how well velocities match)
    """
    metrics = {}
    
    # 1. Position RMS error (lower = more transparent)
    if 'pos_err' in df.columns:
        metrics['pos_rms_error'] = np.sqrt((df['pos_err']**2).mean())
        metrics['pos_mean_error'] = df['pos_err'].abs().mean()
        metrics['pos_max_error'] = df['pos_err'].abs().max()
    
    # 2. Velocity RMS error
    if 'vel_err' in df.columns:
        metrics['vel_rms_error'] = np.sqrt((df['vel_err']**2).mean())
        metrics['vel_mean_error'] = df['vel_err'].abs().mean()
    
    # 3. Tracking bandwidth (estimate from frequency response)
    if 'm1_pos' in df.columns and 'm2_pos' in df.columns:
        # Compute coherence between motor positions
        fs = control_rate  # Sampling frequency
        f, Cxy = signal.coherence(df['m1_pos'].values, df['m2_pos'].values, 
                                   fs=fs, nperseg=min(256, len(df)//4))
        
        # Find -3dB bandwidth (where coherence drops below 0.7)
        bandwidth_idx = np.where(Cxy < 0.7)[0]
        if len(bandwidth_idx) > 0:
            metrics['tracking_bandwidth_hz'] = f[bandwidth_idx[0]]
        else:
            metrics['tracking_bandwidth_hz'] = f[-1]  # Full bandwidth
    
    # 4. Velocity correlation (0-1, higher = better tracking)
    if 'm1_vel' in df.columns and 'm2_vel' in df.columns:
        correlation = np.corrcoef(df['m1_vel'].values, df['m2_vel'].values)[0, 1]
        metrics['velocity_correlation'] = correlation
    
    # 5. Response time (estimate from position error autocorrelation)
    # When human moves motor 1, how fast does motor 2 follow?
    if 'pos_err' in df.columns:
        # Find time constant of position error decay
        pos_err = df['pos_err'].values
        if len(pos_err) > 100:
            # Compute autocorrelation
            acf = np.correlate(pos_err - pos_err.mean(), pos_err - pos_err.mean(), mode='full')
            acf = acf[len(acf)//2:]
            acf = acf / acf[0]
            
            # Find time to decay to 1/e (63%)
            decay_idx = np.where(acf < 1/np.e)[0]
            if len(decay_idx) > 0:
                response_time_samples = decay_idx[0]
                metrics['response_time_ms'] = (response_time_samples / control_rate) * 1000
            else:
                metrics['response_time_ms'] = None
    
    return metrics


def compute_stability_metrics(df, control_rate):
    """
    Stability = system doesn't oscillate or diverge
    
    Metrics:
    1. Position error variance (lower = more stable)
    2. Torque command smoothness (less variation = more stable)
    3. Oscillation detection (spectral peaks in error signal)
    4. Maximum consecutive packet losses
    """
    metrics = {}
    
    # 1. Position error variance (instability causes large variance)
    if 'pos_err' in df.columns:
        metrics['pos_err_variance'] = df['pos_err'].var()
        metrics['pos_err_std'] = df['pos_err'].std()
    
    # 2. Torque command smoothness (unstable systems have noisy torques)
    if 'torque1' in df.columns:
        torque_diff = np.diff(df['torque1'].values)
        metrics['torque_roughness'] = np.sqrt((torque_diff**2).mean())
        metrics['torque_max_jump'] = np.abs(torque_diff).max()
    
    # 3. Oscillation detection (find spectral peaks in position error)
    if 'pos_err' in df.columns and len(df) > 512:
        # FFT of position error
        pos_err = df['pos_err'].values
        pos_err = pos_err - pos_err.mean()  # Remove DC
        
        N = len(pos_err)
        yf = fft(pos_err)
        xf = fftfreq(N, 1/control_rate)[:N//2]
        power = 2.0/N * np.abs(yf[:N//2])
        
        # Find peaks above threshold (excluding DC and high freq noise)
        valid_range = (xf > 1) & (xf < control_rate/4)
        if valid_range.any():
            power_valid = power[valid_range]
            xf_valid = xf[valid_range]
            
            # Check for resonant peaks (>3x mean power)
            mean_power = power_valid.mean()
            peak_threshold = mean_power * 3
            peaks = np.where(power_valid > peak_threshold)[0]
            
            if len(peaks) > 0:
                dominant_freq = xf_valid[peaks[np.argmax(power_valid[peaks])]]
                metrics['oscillation_frequency_hz'] = dominant_freq
                metrics['oscillation_magnitude'] = power_valid[peaks].max()
            else:
                metrics['oscillation_frequency_hz'] = None
                metrics['oscillation_magnitude'] = 0
    
    # 4. Maximum consecutive packet losses (from packets_stale jumps)
    if 'packets_stale' in df.columns:
        stale_diff = df['packets_stale'].diff().fillna(0)
        metrics['max_consecutive_losses'] = int(stale_diff.max())
        metrics['mean_consecutive_losses'] = stale_diff[stale_diff > 0].mean() if (stale_diff > 0).any() else 0
    
    return metrics


def compute_latency_metrics(df):
    """Round-trip time and latency statistics"""
    metrics = {}
    
    if 'rtt_ms' in df.columns:
        rtt = df['rtt_ms'].dropna()
        if len(rtt) > 0:
            metrics['rtt_mean_ms'] = rtt.mean()
            metrics['rtt_std_ms'] = rtt.std()
            metrics['rtt_min_ms'] = rtt.min()
            metrics['rtt_max_ms'] = rtt.max()
            metrics['rtt_p95_ms'] = rtt.quantile(0.95)
            metrics['rtt_p99_ms'] = rtt.quantile(0.99)
    
    return metrics


def analyze_single_log(log_path):
    """Analyze a single CSV log file"""
    print(f"\nAnalyzing: {log_path.name}")
    
    df = pd.read_csv(log_path)
    control_rate = parse_control_rate_from_filename(log_path.name)
    
    if control_rate is None:
        print(f"  Warning: Could not parse control rate from filename")
        control_rate = 500  # Default guess
    
    print(f"  Control rate: {control_rate} Hz")
    print(f"  Duration: {df['time'].iloc[-1] - df['time'].iloc[0]:.1f} sec")
    print(f"  Samples: {len(df)}")
    
    results = {
        'filename': log_path.name,
        'control_rate_hz': control_rate,
        'duration_sec': df['time'].iloc[-1] - df['time'].iloc[0],
        'num_samples': len(df)
    }
    
    # Compute all metrics
    packet_loss = compute_packet_loss_rate(df)
    if packet_loss is not None:
        results['packet_loss_percent'] = packet_loss
        print(f"  Packet loss: {packet_loss:.1f}%")
    
    transparency = compute_transparency_metrics(df, control_rate)
    results.update(transparency)
    
    stability = compute_stability_metrics(df, control_rate)
    results.update(stability)
    
    latency = compute_latency_metrics(df)
    results.update(latency)
    
    # Print key metrics
    if 'pos_rms_error' in results:
        print(f"  Position RMS error: {results['pos_rms_error']:.4f} rad ({np.degrees(results['pos_rms_error']):.2f}°)")
    if 'tracking_bandwidth_hz' in results:
        print(f"  Tracking bandwidth: {results['tracking_bandwidth_hz']:.1f} Hz")
    if 'torque_roughness' in results:
        print(f"  Torque roughness: {results['torque_roughness']:.4f} Nm/sample")
    if 'oscillation_frequency_hz' in results and results['oscillation_frequency_hz'] is not None:
        print(f"  ⚠️  Oscillation detected at {results['oscillation_frequency_hz']:.1f} Hz")
    
    return results, df


def plot_tradeoff_curves(results_df, output_dir):
    """
    Generate trade-off plots showing optimal control rate selection
    """
    output_dir = Path(output_dir)
    output_dir.mkdir(exist_ok=True, parents=True)
    
    rates = results_df['control_rate_hz'].values
    
    # Figure 1: Packet Loss vs Control Rate
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # Plot 1: Packet loss
    ax = axes[0, 0]
    if 'packet_loss_percent' in results_df.columns:
        ax.plot(rates, results_df['packet_loss_percent'], 'o-', linewidth=2, markersize=8)
        ax.set_xlabel('Control Rate (Hz)', fontsize=12)
        ax.set_ylabel('Packet Loss (%)', fontsize=12)
        ax.set_title('Packet Loss vs Control Rate', fontsize=14, fontweight='bold')
        ax.grid(True, alpha=0.3)
    
    # Plot 2: Transparency (lower error = better)
    ax = axes[0, 1]
    if 'pos_rms_error' in results_df.columns:
        pos_error_deg = np.degrees(results_df['pos_rms_error'])
        ax.plot(rates, pos_error_deg, 's-', linewidth=2, markersize=8, color='green')
        ax.set_xlabel('Control Rate (Hz)', fontsize=12)
        ax.set_ylabel('Position RMS Error (degrees)', fontsize=12)
        ax.set_title('Transparency: Position Tracking Error', fontsize=14, fontweight='bold')
        ax.grid(True, alpha=0.3)
    
    # Plot 3: Stability (lower roughness = better)
    ax = axes[1, 0]
    if 'torque_roughness' in results_df.columns:
        ax.plot(rates, results_df['torque_roughness'], '^-', linewidth=2, markersize=8, color='red')
        ax.set_xlabel('Control Rate (Hz)', fontsize=12)
        ax.set_ylabel('Torque Roughness (Nm/sample)', fontsize=12)
        ax.set_title('Stability: Torque Command Smoothness', fontsize=14, fontweight='bold')
        ax.grid(True, alpha=0.3)
    
    # Plot 4: Latency
    ax = axes[1, 1]
    if 'rtt_mean_ms' in results_df.columns:
        ax.plot(rates, results_df['rtt_mean_ms'], 'o-', linewidth=2, markersize=8, color='purple', label='Mean RTT')
        if 'rtt_p95_ms' in results_df.columns:
            ax.plot(rates, results_df['rtt_p95_ms'], 's--', linewidth=2, markersize=6, color='orange', label='95th percentile')
        ax.set_xlabel('Control Rate (Hz)', fontsize=12)
        ax.set_ylabel('Round-Trip Time (ms)', fontsize=12)
        ax.set_title('Communication Latency', fontsize=14, fontweight='bold')
        ax.legend()
        ax.grid(True, alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(output_dir / 'control_rate_tradeoff_overview.png', dpi=300, bbox_inches='tight')
    print(f"\n✅ Saved: {output_dir / 'control_rate_tradeoff_overview.png'}")
    
    # Figure 2: Pareto frontier (Transparency vs Stability)
    fig, ax = plt.subplots(figsize=(10, 8))
    
    if 'pos_rms_error' in results_df.columns and 'torque_roughness' in results_df.columns:
        transparency_score = np.degrees(results_df['pos_rms_error'])  # Lower = better
        stability_score = results_df['torque_roughness']  # Lower = better
        
        # Plot each point
        scatter = ax.scatter(transparency_score, stability_score, 
                           c=rates, s=200, cmap='viridis', 
                           edgecolors='black', linewidth=2, alpha=0.8)
        
        # Annotate with control rates
        for i, rate in enumerate(rates):
            ax.annotate(f'{rate} Hz', 
                       (transparency_score.iloc[i], stability_score.iloc[i]),
                       xytext=(10, 10), textcoords='offset points',
                       fontsize=10, fontweight='bold',
                       bbox=dict(boxstyle='round,pad=0.3', facecolor='yellow', alpha=0.7))
        
        # Ideal point (bottom-left corner)
        ax.plot(transparency_score.min(), stability_score.min(), 'r*', 
               markersize=20, label='Ideal (transparent & stable)')
        
        ax.set_xlabel('Position RMS Error (degrees) → Less Transparent', fontsize=12)
        ax.set_ylabel('Torque Roughness (Nm/sample) → Less Stable', fontsize=12)
        ax.set_title('Transparency-Stability Trade-off\n(Optimal: Bottom-Left)', 
                    fontsize=14, fontweight='bold')
        ax.grid(True, alpha=0.3)
        ax.legend()
        
        # Add colorbar for control rate
        cbar = plt.colorbar(scatter, ax=ax)
        cbar.set_label('Control Rate (Hz)', fontsize=12)
        
        plt.tight_layout()
        plt.savefig(output_dir / 'pareto_frontier_transparency_stability.png', dpi=300, bbox_inches='tight')
        print(f"✅ Saved: {output_dir / 'pareto_frontier_transparency_stability.png'}")
    
    plt.show()


def find_optimal_rate(results_df):
    """
    Find optimal control rate using multi-objective optimization
    
    Objective: Minimize weighted sum of:
    - Position error (want low)
    - Torque roughness (want low)
    - Packet loss (want low)
    """
    print("\n" + "="*70)
    print("OPTIMAL CONTROL RATE SELECTION")
    print("="*70)
    
    # Normalize metrics to [0, 1] range
    def normalize(series):
        return (series - series.min()) / (series.max() - series.min() + 1e-10)
    
    # Weights (tune based on priorities)
    weights = {
        'transparency': 0.4,  # Position tracking error
        'stability': 0.4,     # Torque smoothness
        'packet_loss': 0.2    # Communication reliability
    }
    
    scores = pd.DataFrame()
    scores['control_rate_hz'] = results_df['control_rate_hz']
    
    # Transparency (lower error = better → invert)
    if 'pos_rms_error' in results_df.columns:
        scores['transparency_score'] = 1 - normalize(results_df['pos_rms_error'])
    
    # Stability (lower roughness = better → invert)
    if 'torque_roughness' in results_df.columns:
        scores['stability_score'] = 1 - normalize(results_df['torque_roughness'])
    
    # Packet loss (lower = better → invert)
    if 'packet_loss_percent' in results_df.columns:
        scores['packet_loss_score'] = 1 - normalize(results_df['packet_loss_percent'])
    
    # Compute weighted total score
    score_cols = [col for col in scores.columns if 'score' in col]
    if len(score_cols) > 0:
        scores['total_score'] = 0
        for col in score_cols:
            weight_key = col.replace('_score', '')
            weight = weights.get(weight_key, 0.33)
            scores['total_score'] += scores[col] * weight
        
        # Find optimal
        optimal_idx = scores['total_score'].idxmax()
        optimal_rate = scores.loc[optimal_idx, 'control_rate_hz']
        optimal_score = scores.loc[optimal_idx, 'total_score']
        
        print(f"\n📊 Scoring Results:")
        print(scores.to_string(index=False))
        
        print(f"\n🎯 OPTIMAL CONTROL RATE: {optimal_rate:.0f} Hz")
        print(f"   Total Score: {optimal_score:.3f} / 1.0")
        print(f"\n   Weights used:")
        for key, val in weights.items():
            print(f"     - {key}: {val:.1f}")
        
        # Print characteristics of optimal rate
        optimal_results = results_df[results_df['control_rate_hz'] == optimal_rate].iloc[0]
        print(f"\n   Performance at {optimal_rate:.0f} Hz:")
        if 'packet_loss_percent' in optimal_results:
            print(f"     • Packet loss: {optimal_results['packet_loss_percent']:.1f}%")
        if 'pos_rms_error' in optimal_results:
            print(f"     • Position RMS error: {np.degrees(optimal_results['pos_rms_error']):.2f}°")
        if 'tracking_bandwidth_hz' in optimal_results:
            print(f"     • Tracking bandwidth: {optimal_results['tracking_bandwidth_hz']:.1f} Hz")
        if 'torque_roughness' in optimal_results:
            print(f"     • Torque roughness: {optimal_results['torque_roughness']:.4f} Nm/sample")
        if 'rtt_mean_ms' in optimal_results:
            print(f"     • Mean RTT: {optimal_results['rtt_mean_ms']:.2f} ms")
        
        return optimal_rate, scores
    
    return None, None


def main():
    parser = argparse.ArgumentParser(description='Analyze control rate trade-offs')
    parser.add_argument('--logdir', type=str, required=True,
                       help='Directory containing CSV logs from different control rates')
    parser.add_argument('--output', type=str, default='./analysis_output',
                       help='Output directory for plots')
    parser.add_argument('--weights', type=str, default='0.4,0.4,0.2',
                       help='Weights for transparency,stability,packet_loss (default: 0.4,0.4,0.2)')
    
    args = parser.parse_args()
    
    logdir = Path(args.logdir)
    if not logdir.exists():
        print(f"❌ Error: Directory not found: {logdir}")
        return
    
    # Find all CSV logs
    log_files = sorted(logdir.glob('*.csv'))
    if len(log_files) == 0:
        print(f"❌ Error: No CSV files found in {logdir}")
        return
    
    print(f"Found {len(log_files)} log files")
    
    # Analyze each log
    all_results = []
    all_dataframes = {}
    
    for log_path in log_files:
        try:
            results, df = analyze_single_log(log_path)
            all_results.append(results)
            all_dataframes[results['control_rate_hz']] = df
        except Exception as e:
            print(f"  ❌ Error analyzing {log_path.name}: {e}")
            continue
    
    if len(all_results) == 0:
        print("❌ No logs could be analyzed")
        return
    
    # Create results DataFrame
    results_df = pd.DataFrame(all_results)
    results_df = results_df.sort_values('control_rate_hz')
    
    # Generate plots
    plot_tradeoff_curves(results_df, args.output)
    
    # Find optimal rate
    optimal_rate, scores = find_optimal_rate(results_df)
    
    # Save results to CSV
    output_path = Path(args.output) / 'control_rate_analysis_results.csv'
    results_df.to_csv(output_path, index=False)
    print(f"\n✅ Saved detailed results: {output_path}")
    
    if scores is not None:
        scores_path = Path(args.output) / 'control_rate_scores.csv'
        scores.to_csv(scores_path, index=False)
        print(f"✅ Saved scores: {scores_path}")
    
    print("\n" + "="*70)
    print("ANALYSIS COMPLETE")
    print("="*70)


if __name__ == '__main__':
    main()
