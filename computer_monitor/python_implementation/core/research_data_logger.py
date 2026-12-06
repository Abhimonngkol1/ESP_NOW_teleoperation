#!/usr/bin/env python3
"""
Comprehensive Data Logger for Bilateral Teleoperation Research

This script logs detailed metrics for scientific analysis including:
1. Communication layer: latency, packet loss, jitter, throughput
2. Control layer: position tracking, velocity tracking, torque commands
3. System performance: timing consistency, saturation events
4. Statistical analysis: histograms, CDFs, time-series

Inspired by:
- ElectricUI latency benchmarking methodology
- Linux-ESPNOW real-time control experiments
- Ben Katz's motor control research
"""

import numpy as np
import matplotlib.pyplot as plt
import matplotlib.gridspec as gridspec
from collections import deque
from dataclasses import dataclass, field
import time
import json
import csv
from pathlib import Path
from datetime import datetime
import threading
from typing import List, Dict, Tuple

@dataclass
class ExperimentConfig:
    """Configuration for the experiment"""
    name: str = "bilateral_teleop_experiment"
    duration_seconds: float = 60.0
    control_frequency_hz: float = 100.0
    esp32_frequency_hz: float = 20.0
    kp: float = 10.0
    kd: float = 1.0
    damping: float = 0.3
    torque_clamp: float = 2.0
    use_kalman_filter: bool = False
    kalman_process_noise: float = 0.001
    kalman_measurement_noise: float = 0.05
    description: str = ""
    
    def to_dict(self):
        return {
            'name': self.name,
            'duration_seconds': self.duration_seconds,
            'control_frequency_hz': self.control_frequency_hz,
            'esp32_frequency_hz': self.esp32_frequency_hz,
            'control_gains': {
                'kp': self.kp,
                'kd': self.kd,
                'damping': self.damping,
                'torque_clamp': self.torque_clamp
            },
            'kalman_filter': {
                'enabled': self.use_kalman_filter,
                'process_noise': self.kalman_process_noise,
                'measurement_noise': self.kalman_measurement_noise
            },
            'description': self.description,
            'timestamp': datetime.now().isoformat()
        }

@dataclass
class DataPoint:
    """Single data point for time-series logging"""
    timestamp_us: int
    motor1_pos: float
    motor1_vel: float
    motor1_torque: float
    motor2_pos: float
    motor2_vel: float
    motor2_torque: float
    cmd_torque1: float
    cmd_torque2: float
    position_error: float
    velocity_error: float
    # Kalman filtered values (optional, None if filtering disabled)
    motor1_pos_filtered: float = None
    motor1_vel_filtered: float = None
    motor2_pos_filtered: float = None
    motor2_vel_filtered: float = None
    
class ResearchDataLogger:
    """
    Comprehensive data logger for scientific analysis
    Based on methodology from ElectricUI and Linux-ESPNOW papers
    """
    
    def __init__(self, config: ExperimentConfig, output_dir: str = "./experiment_data"):
        self.config = config
        self.output_dir = Path(output_dir)
        self.output_dir.mkdir(parents=True, exist_ok=True)
        
        # Time-series data storage
        self.max_samples = int(config.duration_seconds * config.control_frequency_hz * 1.2)
        self.data_points: List[DataPoint] = []
        
        # Communication metrics
        self.packet_rx_times = {'motor1': [], 'motor2': []}  # Reception timestamps (us)
        self.packet_rx_intervals = {'motor1': [], 'motor2': []}  # Inter-arrival times
        self.round_trip_times = []  # RTT measurements (us) - computer-based
        self.esp32_to_esp32_latencies = []  # NEW: ESP32-to-ESP32 one-way latencies (us) - COMPARISON METRIC!
        self.packet_loss_events = []  # List of (timestamp, motor_id, count)
        
        # Control performance metrics
        self.position_errors = []
        self.velocity_errors = []
        self.torque_commands = {'motor1': [], 'motor2': []}
        self.saturation_events = []  # (timestamp, motor_id, velocity)
        
        # Statistical bins for histograms
        self.rtt_bins = np.linspace(0, 5000, 100)  # 0-5ms in 50us bins
        self.position_error_bins = np.linspace(0, 1.0, 100)  # 0-1 rad
        self.velocity_bins = np.linspace(-50, 50, 100)  # -50 to 50 rad/s
        
        # Experiment metadata
        self.start_time = None
        self.experiment_id = f"{config.name}_{datetime.now().strftime('%Y%m%d_%H%M%S')}"
        
        print(f"📊 Research Data Logger Initialized")
        print(f"   Experiment ID: {self.experiment_id}")
        print(f"   Max samples: {self.max_samples}")
        print(f"   Output directory: {self.output_dir}")
    
    def start_experiment(self):
        """Mark experiment start time"""
        self.start_time = time.perf_counter_ns() // 1000
        print(f"\n🚀 Experiment started at t=0")
    
    def log_data_point(self, dp: DataPoint):
        """Log a single data point"""
        if len(self.data_points) < self.max_samples:
            self.data_points.append(dp)
            self.position_errors.append(dp.position_error)
            self.velocity_errors.append(dp.velocity_error)
            self.torque_commands['motor1'].append(dp.cmd_torque1)
            self.torque_commands['motor2'].append(dp.cmd_torque2)
    
    def log_packet_reception(self, motor_id: str, timestamp_us: int):
        """Log packet reception event"""
        motor_key = f'motor{motor_id}'
        if motor_key in self.packet_rx_times:
            prev_times = self.packet_rx_times[motor_key]
            if len(prev_times) > 0:
                interval = timestamp_us - prev_times[-1]
                self.packet_rx_intervals[motor_key].append(interval)
            self.packet_rx_times[motor_key].append(timestamp_us)
    
    def log_round_trip_time(self, rtt_us: float):
        """Log round-trip time measurement (computer-based)"""
        self.round_trip_times.append(rtt_us)
    
    def log_esp32_latency(self, latency_us: float):
        """Log ESP32-to-ESP32 one-way latency measurement (COMPARISON METRIC!)"""
        self.esp32_to_esp32_latencies.append(latency_us)
    
    def log_saturation_event(self, timestamp_us: int, motor_id: int, velocity: float):
        """Log velocity saturation event"""
        self.saturation_events.append((timestamp_us, motor_id, velocity))
    
    def log_packet_loss(self, timestamp_us: int, motor_id: int, consecutive_lost: int):
        """Log packet loss event"""
        self.packet_loss_events.append((timestamp_us, motor_id, consecutive_lost))
    
    def compute_statistics(self) -> Dict:
        """Compute comprehensive statistics for the experiment"""
        stats = {}
        
        # Communication statistics
        if self.round_trip_times:
            stats['latency_rtt'] = {
                'mean_us': np.mean(self.round_trip_times),
                'std_us': np.std(self.round_trip_times),
                'min_us': np.min(self.round_trip_times),
                'max_us': np.max(self.round_trip_times),
                'median_us': np.median(self.round_trip_times),
                'p95_us': np.percentile(self.round_trip_times, 95),
                'p99_us': np.percentile(self.round_trip_times, 99)
            }
        
        # NEW: ESP32-to-ESP32 latency (THE KEY COMPARISON METRIC!)
        if self.esp32_to_esp32_latencies:
            stats['latency_esp32_to_esp32'] = {
                'mean_us': np.mean(self.esp32_to_esp32_latencies),
                'std_us': np.std(self.esp32_to_esp32_latencies),
                'min_us': np.min(self.esp32_to_esp32_latencies),
                'max_us': np.max(self.esp32_to_esp32_latencies),
                'median_us': np.median(self.esp32_to_esp32_latencies),
                'p50_us': np.percentile(self.esp32_to_esp32_latencies, 50),
                'p95_us': np.percentile(self.esp32_to_esp32_latencies, 95),
                'p99_us': np.percentile(self.esp32_to_esp32_latencies, 99),
                'note': 'This is the true ESP32-to-ESP32 communication latency for comparison'
            }
        
        # Packet reception statistics
        stats['packet_reception'] = {}
        for motor_key in ['motor1', 'motor2']:
            intervals = self.packet_rx_intervals[motor_key]
            if intervals:
                expected_interval_us = 1_000_000 / self.config.esp32_frequency_hz
                stats['packet_reception'][motor_key] = {
                    'total_packets': len(self.packet_rx_times[motor_key]),
                    'mean_interval_us': np.mean(intervals),
                    'std_interval_us': np.std(intervals),
                    'expected_interval_us': expected_interval_us,
                    'jitter_us': np.std(intervals),
                    'actual_rate_hz': 1_000_000 / np.mean(intervals) if intervals else 0
                }
        
        # Control performance statistics
        if self.position_errors:
            stats['position_tracking'] = {
                'mean_error_rad': np.mean(np.abs(self.position_errors)),
                'std_error_rad': np.std(self.position_errors),
                'max_error_rad': np.max(np.abs(self.position_errors)),
                'rms_error_rad': np.sqrt(np.mean(np.square(self.position_errors)))
            }
        
        if self.velocity_errors:
            stats['velocity_tracking'] = {
                'mean_error_rad_s': np.mean(np.abs(self.velocity_errors)),
                'std_error_rad_s': np.std(self.velocity_errors),
                'max_error_rad_s': np.max(np.abs(self.velocity_errors))
            }
        
        # Saturation analysis
        stats['saturation'] = {
            'total_events': len(self.saturation_events),
            'motor1_events': sum(1 for _, mid, _ in self.saturation_events if mid == 1),
            'motor2_events': sum(1 for _, mid, _ in self.saturation_events if mid == 2)
        }
        
        # Packet loss analysis
        if self.packet_loss_events:
            consecutive_losses = [count for _, _, count in self.packet_loss_events]
            stats['packet_loss'] = {
                'total_events': len(self.packet_loss_events),
                'mean_consecutive': np.mean(consecutive_losses),
                'max_consecutive': np.max(consecutive_losses)
            }
        
        return stats
    
    def save_data(self):
        """Save all collected data to files"""
        exp_dir = self.output_dir / self.experiment_id
        exp_dir.mkdir(parents=True, exist_ok=True)
        
        print(f"\n💾 Saving experiment data to {exp_dir}")
        
        # Save configuration
        with open(exp_dir / "config.json", 'w') as f:
            json.dump(self.config.to_dict(), f, indent=2)
        
        # Save time-series data
        if self.data_points:
            with open(exp_dir / "timeseries.csv", 'w', newline='') as f:
                writer = csv.writer(f)
                # Check if Kalman filtering was used
                if self.config.use_kalman_filter:
                    writer.writerow(['timestamp_us', 
                                   'motor1_pos_raw', 'motor1_vel_raw', 'motor1_torque',
                                   'motor2_pos_raw', 'motor2_vel_raw', 'motor2_torque',
                                   'motor1_pos_filtered', 'motor1_vel_filtered',
                                   'motor2_pos_filtered', 'motor2_vel_filtered',
                                   'cmd_torque1', 'cmd_torque2', 'pos_error', 'vel_error'])
                    for dp in self.data_points:
                        writer.writerow([dp.timestamp_us, 
                                       dp.motor1_pos, dp.motor1_vel, dp.motor1_torque,
                                       dp.motor2_pos, dp.motor2_vel, dp.motor2_torque,
                                       dp.motor1_pos_filtered, dp.motor1_vel_filtered,
                                       dp.motor2_pos_filtered, dp.motor2_vel_filtered,
                                       dp.cmd_torque1, dp.cmd_torque2, dp.position_error, dp.velocity_error])
                else:
                    writer.writerow(['timestamp_us', 'motor1_pos', 'motor1_vel', 'motor1_torque',
                                   'motor2_pos', 'motor2_vel', 'motor2_torque',
                                   'cmd_torque1', 'cmd_torque2', 'pos_error', 'vel_error'])
                    for dp in self.data_points:
                        writer.writerow([dp.timestamp_us, dp.motor1_pos, dp.motor1_vel, dp.motor1_torque,
                                       dp.motor2_pos, dp.motor2_vel, dp.motor2_torque,
                                       dp.cmd_torque1, dp.cmd_torque2, dp.position_error, dp.velocity_error])
            print(f"   ✓ Saved {len(self.data_points)} time-series samples")
        
        # Save packet reception times
        for motor_key in ['motor1', 'motor2']:
            times = self.packet_rx_times[motor_key]
            if times:
                np.savetxt(exp_dir / f"{motor_key}_rx_times.csv", times, delimiter=',', header='timestamp_us')
        
        # Save round-trip times
        if self.round_trip_times:
            np.savetxt(exp_dir / "round_trip_times.csv", self.round_trip_times, delimiter=',', header='rtt_us')
            print(f"   ✓ Saved {len(self.round_trip_times)} RTT measurements")
        
        # Save ESP32-to-ESP32 latencies (COMPARISON METRIC!)
        if self.esp32_to_esp32_latencies:
            np.savetxt(exp_dir / "esp32_to_esp32_latencies.csv", self.esp32_to_esp32_latencies, 
                      delimiter=',', header='latency_us')
            print(f"   ✓ Saved {len(self.esp32_to_esp32_latencies)} ESP32-ESP32 latency measurements")
        
        # Save statistics
        stats = self.compute_statistics()
        with open(exp_dir / "statistics.json", 'w') as f:
            json.dump(stats, f, indent=2)
        print(f"   ✓ Saved statistics")
        
        # Save saturation events
        if self.saturation_events:
            with open(exp_dir / "saturation_events.csv", 'w', newline='') as f:
                writer = csv.writer(f)
                writer.writerow(['timestamp_us', 'motor_id', 'velocity_rad_s'])
                writer.writerows(self.saturation_events)
            print(f"   ✓ Saved {len(self.saturation_events)} saturation events")
        
        return exp_dir
    
    def generate_plots(self, save_dir: Path = None):
        """Generate comprehensive plots for the research paper"""
        if save_dir is None:
            save_dir = self.output_dir / self.experiment_id
        
        print(f"\n📈 Generating research plots...")
        
        # Create figure with multiple subplots
        fig = plt.figure(figsize=(16, 12))
        gs = gridspec.GridSpec(4, 3, figure=fig, hspace=0.3, wspace=0.3)
        
        # 1. Latency Histogram (like ElectricUI)
        if self.round_trip_times:
            ax1 = fig.add_subplot(gs[0, 0])
            ax1.hist(np.array(self.round_trip_times) / 1000, bins=50, color='steelblue', edgecolor='black', alpha=0.7)
            ax1.axvline(np.mean(self.round_trip_times) / 1000, color='red', linestyle='--', linewidth=2, label='Mean')
            ax1.set_xlabel('Round-Trip Time (ms)')
            ax1.set_ylabel('Count')
            ax1.set_title('Latency Distribution')
            ax1.legend()
            ax1.grid(True, alpha=0.3)
        
        # 2. Packet Reception Jitter (like Linux-ESPNOW)
        ax2 = fig.add_subplot(gs[0, 1])
        for motor_key, color in [('motor1', 'blue'), ('motor2', 'red')]:
            intervals = np.array(self.packet_rx_intervals[motor_key]) / 1000
            if len(intervals) > 0:
                ax2.hist(intervals, bins=50, alpha=0.5, label=motor_key.capitalize(), color=color, edgecolor='black')
        expected_interval_ms = 1000 / self.config.esp32_frequency_hz
        ax2.axvline(expected_interval_ms, color='green', linestyle='--', linewidth=2, label=f'Expected ({expected_interval_ms:.1f}ms)')
        ax2.set_xlabel('Inter-Arrival Time (ms)')
        ax2.set_ylabel('Count')
        ax2.set_title('Packet Reception Jitter')
        ax2.legend()
        ax2.grid(True, alpha=0.3)
        
        # 3. Position Error CDF
        if self.position_errors:
            ax3 = fig.add_subplot(gs[0, 2])
            sorted_errors = np.sort(np.abs(self.position_errors))
            cdf = np.arange(1, len(sorted_errors) + 1) / len(sorted_errors)
            ax3.plot(sorted_errors, cdf * 100, linewidth=2, color='purple')
            ax3.axvline(np.median(np.abs(self.position_errors)), color='red', linestyle='--', label='Median')
            ax3.set_xlabel('Position Error (rad)')
            ax3.set_ylabel('Cumulative Probability (%)')
            ax3.set_title('Position Error CDF')
            ax3.legend()
            ax3.grid(True, alpha=0.3)
        
        # 4. Time-series: Position Tracking
        if self.data_points:
            ax4 = fig.add_subplot(gs[1, :])
            times = np.array([dp.timestamp_us for dp in self.data_points]) / 1_000_000
            times = times - times[0]  # Relative time
            pos1 = [dp.motor1_pos for dp in self.data_points]
            pos2 = [dp.motor2_pos for dp in self.data_points]
            ax4.plot(times, pos1, label='Motor 1', color='blue', linewidth=1.5, alpha=0.8)
            ax4.plot(times, pos2, label='Motor 2', color='red', linewidth=1.5, alpha=0.8)
            ax4.set_xlabel('Time (s)')
            ax4.set_ylabel('Position (rad)')
            ax4.set_title('Position Tracking Over Time')
            ax4.legend()
            ax4.grid(True, alpha=0.3)
        
        # 5. Time-series: Velocity
        if self.data_points:
            ax5 = fig.add_subplot(gs[2, :])
            vel1 = [dp.motor1_vel for dp in self.data_points]
            vel2 = [dp.motor2_vel for dp in self.data_points]
            ax5.plot(times, vel1, label='Motor 1', color='blue', linewidth=1.5, alpha=0.8)
            ax5.plot(times, vel2, label='Motor 2', color='red', linewidth=1.5, alpha=0.8)
            ax5.axhline(40, color='orange', linestyle='--', linewidth=1, label='80% Limit')
            ax5.axhline(-40, color='orange', linestyle='--', linewidth=1)
            ax5.axhline(50, color='red', linestyle='--', linewidth=1, label='Saturation')
            ax5.axhline(-50, color='red', linestyle='--', linewidth=1)
            ax5.set_xlabel('Time (s)')
            ax5.set_ylabel('Velocity (rad/s)')
            ax5.set_title('Velocity Over Time')
            ax5.legend()
            ax5.grid(True, alpha=0.3)
        
        # 6. Torque Commands Distribution
        ax6 = fig.add_subplot(gs[3, 0])
        all_torques = self.torque_commands['motor1'] + self.torque_commands['motor2']
        if all_torques:
            ax6.hist(all_torques, bins=50, color='green', edgecolor='black', alpha=0.7)
            ax6.axvline(self.config.torque_clamp, color='red', linestyle='--', linewidth=2, label=f'Clamp (±{self.config.torque_clamp})')
            ax6.axvline(-self.config.torque_clamp, color='red', linestyle='--', linewidth=2)
            ax6.set_xlabel('Torque Command (N·m)')
            ax6.set_ylabel('Count')
            ax6.set_title('Torque Command Distribution')
            ax6.legend()
            ax6.grid(True, alpha=0.3)
        
        # 7. Position Error Over Time
        if self.data_points:
            ax7 = fig.add_subplot(gs[3, 1])
            pos_errors = [dp.position_error for dp in self.data_points]
            ax7.plot(times, np.abs(pos_errors), color='purple', linewidth=1.5, alpha=0.8)
            ax7.set_xlabel('Time (s)')
            ax7.set_ylabel('|Position Error| (rad)')
            ax7.set_title('Position Tracking Error')
            ax7.grid(True, alpha=0.3)
        
        # 8. Summary Statistics Box
        ax8 = fig.add_subplot(gs[3, 2])
        ax8.axis('off')
        stats = self.compute_statistics()
        summary_text = f"EXPERIMENT SUMMARY\n\n"
        summary_text += f"Config: Kp={self.config.kp}, Kd={self.config.kd}\n"
        summary_text += f"Duration: {len(self.data_points) / self.config.control_frequency_hz:.1f}s\n\n"
        
        if 'latency' in stats:
            summary_text += f"Latency (RTT):\n"
            summary_text += f"  Mean: {stats['latency']['mean_us']:.0f} µs\n"
            summary_text += f"  Std: {stats['latency']['std_us']:.0f} µs\n"
            summary_text += f"  P95: {stats['latency']['p95_us']:.0f} µs\n\n"
        
        if 'position_tracking' in stats:
            summary_text += f"Position Error:\n"
            summary_text += f"  Mean: {stats['position_tracking']['mean_error_rad']:.4f} rad\n"
            summary_text += f"  RMS: {stats['position_tracking']['rms_error_rad']:.4f} rad\n"
            summary_text += f"  Max: {stats['position_tracking']['max_error_rad']:.4f} rad\n\n"
        
        if 'saturation' in stats:
            summary_text += f"Saturation Events: {stats['saturation']['total_events']}\n"
        
        ax8.text(0.1, 0.95, summary_text, transform=ax8.transAxes, fontsize=10,
                verticalalignment='top', fontfamily='monospace',
                bbox=dict(boxstyle='round', facecolor='wheat', alpha=0.5))
        
        plt.suptitle(f"Bilateral Teleoperation Analysis - {self.experiment_id}", fontsize=14, fontweight='bold')
        
        # Save figure
        plot_file = save_dir / "analysis_plots.png"
        plt.savefig(plot_file, dpi=300, bbox_inches='tight')
        print(f"   ✓ Saved analysis plots to {plot_file}")
        
        plt.close()
        
        # Generate additional specialized plots
        self._generate_latency_cdf(save_dir)
        self._generate_packet_loss_analysis(save_dir)
    
    def _generate_latency_cdf(self, save_dir: Path):
        """Generate latency CDF plot (like ElectricUI blog)"""
        if not self.round_trip_times:
            return
        
        fig, ax = plt.subplots(figsize=(10, 6))
        sorted_rtt = np.sort(self.round_trip_times) / 1000  # Convert to ms
        cdf = np.arange(1, len(sorted_rtt) + 1) / len(sorted_rtt)
        
        ax.plot(sorted_rtt, cdf * 100, linewidth=2.5, color='steelblue', label='ESP-NOW Bilateral')
        ax.axvline(np.median(sorted_rtt), color='red', linestyle='--', linewidth=2, label=f'Median: {np.median(sorted_rtt):.2f}ms')
        ax.axvline(np.percentile(sorted_rtt, 95), color='orange', linestyle='--', linewidth=2, label=f'P95: {np.percentile(sorted_rtt, 95):.2f}ms')
        
        ax.set_xlabel('Round-Trip Time (ms)', fontsize=12)
        ax.set_ylabel('Cumulative Probability (%)', fontsize=12)
        ax.set_title('Latency Cumulative Distribution Function\n(Similar to ElectricUI Benchmark Methodology)', fontsize=13, fontweight='bold')
        ax.legend(fontsize=11)
        ax.grid(True, alpha=0.3)
        ax.set_xlim(left=0)
        ax.set_ylim([0, 100])
        
        plt.savefig(save_dir / "latency_cdf.png", dpi=300, bbox_inches='tight')
        plt.close()
        print(f"   ✓ Saved latency CDF plot")
    
    def _generate_packet_loss_analysis(self, save_dir: Path):
        """Generate packet loss burst analysis (like Linux-ESPNOW paper)"""
        if not self.packet_loss_events:
            print(f"   ⓘ No packet loss events to analyze")
            return
        
        fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(14, 5))
        
        # Histogram of consecutive packet losses
        consecutive_losses = [count for _, _, count in self.packet_loss_events]
        ax1.hist(consecutive_losses, bins=range(1, max(consecutive_losses) + 2), 
                color='coral', edgecolor='black', alpha=0.7)
        ax1.set_xlabel('Consecutive Packets Lost', fontsize=12)
        ax1.set_ylabel('Frequency', fontsize=12)
        ax1.set_title('Packet Loss Burst Size Distribution\n(Similar to Linux-ESPNOW Analysis)', fontsize=13, fontweight='bold')
        ax1.grid(True, alpha=0.3, axis='y')
        
        # Packet loss events over time
        timestamps = [(ts - self.start_time) / 1_000_000 for ts, _, _ in self.packet_loss_events]
        counts = consecutive_losses
        ax2.scatter(timestamps, counts, alpha=0.6, color='red', s=50)
        ax2.set_xlabel('Time (s)', fontsize=12)
        ax2.set_ylabel('Consecutive Packets Lost', fontsize=12)
        ax2.set_title('Packet Loss Events Over Time', fontsize=13, fontweight='bold')
        ax2.grid(True, alpha=0.3)
        
        plt.tight_layout()
        plt.savefig(save_dir / "packet_loss_analysis.png", dpi=300, bbox_inches='tight')
        plt.close()
        print(f"   ✓ Saved packet loss analysis")

if __name__ == "__main__":
    # Example usage
    config = ExperimentConfig(
        name="balanced_gains_test",
        duration_seconds=30.0,
        kp=10.0,
        kd=1.0,
        damping=0.3,
        torque_clamp=2.0,
        description="Testing balanced control gains with new tuning"
    )
    
    logger = ResearchDataLogger(config)
    logger.start_experiment()
    
    # Simulate some data for demonstration
    print("\\n📊 Simulating data collection...")
    for i in range(1000):
        timestamp = logger.start_time + i * 10000  # 10ms intervals
        dp = DataPoint(
            timestamp_us=timestamp,
            motor1_pos=0.1 * np.sin(i * 0.01),
            motor1_vel=0.1 * np.cos(i * 0.01),
            motor1_torque=0.5 * np.sin(i * 0.01),
            motor2_pos=0.1 * np.sin(i * 0.01 + 0.1),
            motor2_vel=0.1 * np.cos(i * 0.01 + 0.1),
            motor2_torque=0.5 * np.sin(i * 0.01 + 0.1),
            cmd_torque1=0.5 * np.sin(i * 0.01),
            cmd_torque2=0.5 * np.sin(i * 0.01 + 0.1),
            position_error=0.1 * np.abs(np.sin(i * 0.01)),
            velocity_error=0.05 * np.cos(i * 0.01)
        )
        logger.log_data_point(dp)
        logger.log_packet_reception(1, timestamp)
        logger.log_packet_reception(2, timestamp + 100)
        logger.log_round_trip_time(300 + np.random.normal(0, 50))
    
    # Save and generate plots
    exp_dir = logger.save_data()
    logger.generate_plots(exp_dir)
    
    print(f"\\n✅ Demo complete! Check {exp_dir} for outputs")
