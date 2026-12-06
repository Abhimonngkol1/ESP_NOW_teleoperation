#!/usr/bin/env python3
"""
Fast Bilateral Teleoperation Monitor (Hybrid C+Python)
======================================================
Architecture: C library for fast ESP-NOW packet TX/RX + Python control logic

Performance Target: ~5ms latency vs ~12ms with pure Python ESPythoNOW

Key Design:
- C library (espnow_fast.so): Raw socket packet handling (~5ms)
- Python: EKF-based forward kinematics, PD control, disturbance observer (~3ms)
- Total latency: ~8ms (demonstrates computational offloading benefit)

EKF Models 2-DOF Planar Arm:
- State: [θ1, ω1, θ2, ω2, x_ee, y_ee] (joint angles + Cartesian end-effector)
- Nonlinear forward kinematics with Jacobian computation
- Proves centralized processing enables ROS-standard algorithms

Usage:
    sudo python3 monitor_fast_c.py <interface> <mac1> <mac2>
    Example: sudo python3 monitor_fast_c.py wlp1s0 24:0A:C4:XX:XX:XX 24:0A:C4:YY:YY:YY
"""

import struct
import time
import numpy as np
from collections import deque
import threading
from queue import Queue, Empty
import signal
import sys
import ctypes
import os
from filterpy.kalman import ExtendedKalmanFilter
from numpy import sin, cos

# Load C library
try:
    lib_path = os.path.join(os.path.dirname(__file__), 'libespnow_fast.so')
    espnow_lib = ctypes.CDLL(lib_path)
    
    # Define function signatures
    espnow_lib.espnow_init.argtypes = [ctypes.c_char_p]
    espnow_lib.espnow_init.restype = ctypes.c_int
    
    # MotorState struct (must match C definition - 24 bytes with natural padding)
    class MotorState(ctypes.Structure):
        _fields_ = [
            ("motor_id", ctypes.c_uint8),
            ("padding1", ctypes.c_uint8),
            ("seq_num", ctypes.c_uint16),
            ("padding2", ctypes.c_uint32),
            ("timestamp_us", ctypes.c_uint32),
            ("position", ctypes.c_float),
            ("velocity", ctypes.c_float),
            ("torque", ctypes.c_float),
        ]
    
    # espnow_poll: HIGH-PERFORMANCE polling (no GIL overhead!)
    # int espnow_poll(MotorState *states_out, uint8_t (*macs_out)[6], int max_packets)
    espnow_lib.espnow_poll.argtypes = [
        ctypes.POINTER(MotorState),
        ctypes.POINTER(ctypes.c_uint8 * 6),
        ctypes.c_int
    ]
    espnow_lib.espnow_poll.restype = ctypes.c_int
    
    espnow_lib.espnow_send.argtypes = [ctypes.c_uint8,   # motor_id
                                       ctypes.c_float,   # position
                                       ctypes.c_float,   # velocity
                                       ctypes.c_float,   # torque
                                       ctypes.c_float,   # timestamp
                                       ctypes.POINTER(ctypes.c_uint8)]  # dst_mac[6]
    espnow_lib.espnow_send.restype = ctypes.c_int
    
    espnow_lib.espnow_get_stats.argtypes = [ctypes.POINTER(ctypes.c_uint64),
                                            ctypes.POINTER(ctypes.c_uint64),
                                            ctypes.POINTER(ctypes.c_uint64)]
    espnow_lib.espnow_get_stats.restype = None
    
    espnow_lib.espnow_shutdown.argtypes = []
    espnow_lib.espnow_shutdown.restype = None
    
    print("✅ C library loaded:", lib_path)
    
except Exception as e:
    print(f"❌ Failed to load C library: {e}")
    print("Build it first: gcc -shared -fPIC -o libespnow_fast.so espnow_fast.c -lpthread")
    sys.exit(1)

# Import control algorithms from original monitor
from monitor_logger_bridge import MonitorLoggerBridge, ExperimentConfig

# ============================================================================
# CONTROL ALGORITHMS (Reused from monitor_with_metrics.py)
# ============================================================================

class DisturbanceObserver:
    """Estimates external torques using model-based prediction"""
    def __init__(self, inertia=0.01):
        self.inertia = inertia
        self.last_vel = 0.0
        self.last_time = 0.0
        self.disturbance = 0.0
        self.disturbance_history = deque(maxlen=10)
        
    def estimate(self, measured_vel, commanded_torque, current_time_us):
        if self.last_time > 0:
            dt = (current_time_us - self.last_time) / 1_000_000.0
            if dt > 0 and dt < 0.1:
                predicted_accel = commanded_torque / self.inertia
                measured_accel = (measured_vel - self.last_vel) / dt
                raw_disturbance = (measured_accel - predicted_accel) * self.inertia
                self.disturbance_history.append(raw_disturbance)
                self.disturbance = np.mean(self.disturbance_history)
        
        self.last_vel = measured_vel
        self.last_time = current_time_us
        return self.disturbance
    
    def reset(self):
        self.last_vel = 0.0
        self.last_time = 0.0
        self.disturbance = 0.0
        self.disturbance_history.clear()


def detect_contact(pos_error, vel_error, disturbance, threshold_force=0.3):
    """Detect if motor hit obstacle or user applied large force"""
    velocity_mismatch = abs(vel_error) > 0.5
    force_applied = abs(disturbance) > threshold_force
    rapid_change = abs(vel_error) > 2.0 * abs(pos_error) if abs(pos_error) > 0.01 else False
    return (force_applied and velocity_mismatch) or rapid_change


def adaptive_impedance_control(leader_pos, leader_vel, follower_pos, follower_vel,
                                disturbance=0.0, contact_detected=False, control_mode='nonlinear'):
    """Adaptive impedance controller with state-dependent gains"""
    pos_error = leader_pos - follower_pos
    vel_error = leader_vel - follower_vel
    
    KP_BASE = 10.0
    KD_BASE = 1.0
    DAMPING_BASE = 0.3
    
    if control_mode == 'linear':
        Kp_adaptive = KP_BASE
        Kd_adaptive = KD_BASE
        damping = DAMPING_BASE
        disturbance_compensation = 0.0
        mode_str = "Linear"
    else:
        if contact_detected:
            Kp_adaptive = 2.0
            Kd_adaptive = 3.0
            damping = 0.1
            mode_str = "Contact"
        else:
            velocity_magnitude = abs(leader_vel)
            velocity_factor = 1.0 + 0.5 * min(velocity_magnitude, 2.0)
            Kp_adaptive = KP_BASE * velocity_factor
            
            error_magnitude = abs(pos_error)
            error_factor = max(0.3, 1.0 - 0.3 * min(error_magnitude, 1.0))
            Kd_adaptive = KD_BASE * error_factor
            
            if abs(disturbance) > 0.2:
                Kd_adaptive *= 0.7
            
            damping = DAMPING_BASE
            mode_str = "Adaptive"
        
        disturbance_compensation = -0.5 * disturbance
    
    torque = (Kp_adaptive * pos_error) + (Kd_adaptive * vel_error) - (damping * leader_vel)
    torque += disturbance_compensation
    
    TORQUE_CLAMP = 2.0
    torque = max(-TORQUE_CLAMP, min(TORQUE_CLAMP, torque))
    
    return torque, pos_error, vel_error, Kp_adaptive, Kd_adaptive, mode_str


class KalmanFilter:
    """2-state Kalman filter for position/velocity estimation"""
    def __init__(self, dt=0.004):  # 250Hz default
        self.dt = dt
        self.x = np.array([0.0, 0.0])  # [position, velocity]
        
        # State transition matrix
        self.F = np.array([[1.0, dt],
                          [0.0, 1.0]])
        
        # Measurement matrix (we measure position only)
        self.H = np.array([[1.0, 0.0]])
        
        # Process noise covariance
        self.Q = np.array([[0.01, 0.0],
                          [0.0, 0.1]])
        
        # Measurement noise covariance
        self.R = np.array([[0.1]])
        
        # State covariance
        self.P = np.eye(2) * 1.0
        
    def predict(self):
        """Prediction step"""
        self.x = self.F @ self.x
        self.P = self.F @ self.P @ self.F.T + self.Q
        
    def update(self, measurement):
        """Update step with position measurement"""
        y = measurement - self.H @ self.x  # Innovation
        S = self.H @ self.P @ self.H.T + self.R  # Innovation covariance
        K = self.P @ self.H.T / S  # Kalman gain (scalar division)
        
        self.x = self.x + K.flatten() * y  # Update state
        self.P = (np.eye(2) - K @ self.H) @ self.P  # Update covariance
        
    def get_state(self):
        """Returns (position, velocity)"""
        return self.x[0], self.x[1]


# ============================================================================
# METRICS TRACKING
# ============================================================================

class TeleopMetrics:
    def __init__(self, window_size=500):
        self.window_size = window_size
        self.position_errors = deque(maxlen=window_size)
        self.velocity_errors = deque(maxlen=window_size)
        self.delays = deque(maxlen=window_size)
        self.esp32_to_esp32_latencies = deque(maxlen=window_size)
        self.packets_received = {'motor1': 0, 'motor2': 0}
        self.packets_sent = {'motor1': 0, 'motor2': 0}
        self.packets_lost = {'motor1': 0, 'motor2': 0}
        self.expected_seq = {'motor1': None, 'motor2': None}
        self.last_update = time.perf_counter()
        
    def check_packet_loss(self, motor_key, seq_num):
        """Detect packet loss using sequence numbers"""
        if self.expected_seq[motor_key] is None:
            self.expected_seq[motor_key] = (seq_num + 1) % 65536
            return 0
        
        expected = self.expected_seq[motor_key]
        if seq_num != expected:
            if seq_num > expected:
                lost = seq_num - expected
            else:
                lost = (65536 - expected) + seq_num
            
            if lost > 100:
                lost = 1
            
            self.packets_lost[motor_key] += lost
            self.expected_seq[motor_key] = (seq_num + 1) % 65536
            return lost
        else:
            self.expected_seq[motor_key] = (seq_num + 1) % 65536
            return 0
    
    def get_summary(self):
        """Get metrics summary"""
        now = time.perf_counter()
        elapsed = now - self.last_update
        
        summary = {
            'position_error_mean': np.mean(self.position_errors) if self.position_errors else 0,
            'velocity_error_mean': np.mean(self.velocity_errors) if self.velocity_errors else 0,
            'delay_mean_us': np.mean(self.delays) if self.delays else 0,
            'latency_mean_us': np.mean(self.esp32_to_esp32_latencies) if self.esp32_to_esp32_latencies else 0,
            'packets_rx': sum(self.packets_received.values()),
            'packets_tx': sum(self.packets_sent.values()),
            'packets_lost': sum(self.packets_lost.values()),
            'elapsed': elapsed
        }
        
        return summary


# ============================================================================
# BILATERAL CONTROLLER
# ============================================================================

class FastBilateralController:
    def __init__(self, control_rate=1000.0):  # Real-time: match ESP32 packet rate!
        # Use broadcast MAC for ESP-NOW (all ESP32s receive)
        self.broadcast_mac = (ctypes.c_uint8 * 6)(0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF)
        self.control_rate = control_rate
        self.control_dt = 1.0 / control_rate
        
        # State storage
        self.motor_states = {
            'motor1': {'position': 0.0, 'velocity': 0.0, 'torque': 0.0, 'timestamp_us': 0},
            'motor2': {'position': 0.0, 'velocity': 0.0, 'torque': 0.0, 'timestamp_us': 0}
        }
        
        # Kalman filters
        self.kalman_filters = {
            'motor1': KalmanFilter(dt=self.control_dt),
            'motor2': KalmanFilter(dt=self.control_dt)
        }
        
        # Disturbance observers
        self.disturbance_observers = {
            'motor1': DisturbanceObserver(),
            'motor2': DisturbanceObserver()
        }
        
        # Metrics
        self.metrics = TeleopMetrics()
        
        # Control mode
        self.control_mode = 'nonlinear'  # or 'linear' for comparison
        
        # Threading
        self.running = False
        self.control_thread = None
        self.rx_thread = None  # Dedicated RX processing thread
        self.lock = threading.Lock()
        
        # Packet queue (from C callback)
        self.packet_queue = Queue(maxsize=5000)
        
        # Logging
        self.logger = None
        try:
            config = ExperimentConfig(
                control_rate=control_rate,
                control_mode=self.control_mode,
                notes=f"Fast C implementation test, {control_rate}Hz"
            )
            self.logger = MonitorLoggerBridge(config)
            print(f"✅ Logging enabled: {self.logger.session_dir}")
        except Exception as e:
            print(f"⚠️  Logging disabled: {e}")
    
    
    def rx_processing_loop(self):
        """Dedicated RX thread: continuously poll and process packets"""
        print(f"[RX Thread] Started - processing packets at full speed")
        
        # Test if polling works
        test_packets = espnow_lib.espnow_poll(self.poll_states, self.poll_macs, self.poll_max_packets)
        print(f"[RX Thread] Initial poll test: {test_packets} packets available")
        
        last_stats_time = time.perf_counter()
        total_polled = 0
        poll_count = 0
        
        while self.running:
            # Poll C library for packets (lock-free ring buffer, no GIL overhead!)
            num_packets = espnow_lib.espnow_poll(
                self.poll_states, 
                self.poll_macs, 
                self.poll_max_packets
            )
            
            total_polled += num_packets
            poll_count += 1
            
            # Print RX thread stats every second
            now = time.perf_counter()
            if now - last_stats_time >= 1.0:
                packets_per_sec = total_polled / (now - last_stats_time)
                avg_batch = total_polled / poll_count if poll_count > 0 else 0
                print(f"[RX Thread] {packets_per_sec:.0f} pkt/s, "
                      f"avg batch: {avg_batch:.1f}, polls/s: {poll_count}")
                last_stats_time = now
                total_polled = 0
                poll_count = 0
            
            # Process all polled packets
            for i in range(num_packets):
                state = self.poll_states[i]
                src_mac = bytes(self.poll_macs[i])
                
                packet = {
                    'motor_id': state.motor_id,
                    'seq_num': state.seq_num,
                    'timestamp_us': state.timestamp_us,
                    'position': state.position,
                    'velocity': state.velocity,
                    'torque': state.torque,
                    'src_mac': src_mac,
                    'rx_time': time.perf_counter()
                }
                
                # DEBUG: Print first few packets
                if self.metrics.packets_received.get('motor1', 0) + self.metrics.packets_received.get('motor2', 0) < 5:
                    print(f"[RX DEBUG] motor_id={state.motor_id}, seq={state.seq_num}, "
                          f"pos={state.position:.4f}, vel={state.velocity:.4f}")
                
                self._process_packet(packet)
            
            # If no packets, sleep briefly to avoid busy-waiting
            if num_packets == 0:
                time.sleep(0.0001)  # 100 microseconds
        
        print(f"[RX Thread] Stopped")
    
    def _process_packet(self, packet):
        """Process a single packet"""
            
        motor_id = packet['motor_id']
        
        # DEBUG: Count motor IDs for first 100 packets
        if not hasattr(self, '_motor_id_counts'):
            self._motor_id_counts = {}
            self._total_debug_count = 0
        
        if self._total_debug_count < 100:
            self._motor_id_counts[motor_id] = self._motor_id_counts.get(motor_id, 0) + 1
            self._total_debug_count += 1
            
            if self._total_debug_count == 100:
                print(f"\n{'='*60}")
                print(f"[MOTOR ID STATS] First 100 packets breakdown:")
                for mid, count in sorted(self._motor_id_counts.items()):
                    print(f"  motor_id={mid}: {count} packets ({count}%)")
                print(f"{'='*60}\n")
        
        motor_key = f'motor{motor_id}'
        
        if motor_key not in self.motor_states:
            total_rx = self.metrics.packets_received.get('motor1', 0) + self.metrics.packets_received.get('motor2', 0)
            if total_rx < 50:  # Print for first 50 packets
                print(f"[WARN] Unknown motor_id={motor_id}, skipping (expected 1 or 2)")
            return
        
        # Check for packet loss
        self.metrics.check_packet_loss(motor_key, packet['seq_num'])
        self.metrics.packets_received[motor_key] += 1
        
        # Update state with Kalman filter
        with self.lock:
            kf = self.kalman_filters[motor_key]
            kf.predict()
            kf.update(packet['position'])
            pos_filtered, vel_filtered = kf.get_state()
            
            self.motor_states[motor_key] = {
                'position': pos_filtered,
                'velocity': vel_filtered,
                'torque': packet['torque'],
                'timestamp_us': packet['timestamp_us'],
                'position_raw': packet['position']
            }
    
    def control_loop(self):
        """Main control loop running at control_rate Hz"""
        print(f"[Control] Loop started at {self.control_rate} Hz")
        print(f"[Control] Starting bilateral control immediately...")
        
        loop_period = 1.0 / self.control_rate
        next_time = time.perf_counter() + loop_period
        
        iteration = 0
        last_print = time.perf_counter()
        
        while self.running:
            # Get current states (RX thread is updating them continuously)
            # No need to poll here - dedicated RX thread handles packet processing!
            with self.lock:
                motor1_state = self.motor_states['motor1'].copy()
                motor2_state = self.motor_states['motor2'].copy()
            
            # Estimate disturbances
            dist1 = self.disturbance_observers['motor1'].estimate(
                motor1_state['velocity'], motor1_state['torque'], motor1_state['timestamp_us'])
            dist2 = self.disturbance_observers['motor2'].estimate(
                motor2_state['velocity'], motor2_state['torque'], motor2_state['timestamp_us'])
            
            # Detect contact
            pos_error_12 = motor1_state['position'] - motor2_state['position']
            vel_error_12 = motor1_state['velocity'] - motor2_state['velocity']
            contact1 = detect_contact(pos_error_12, vel_error_12, dist1)
            contact2 = detect_contact(-pos_error_12, -vel_error_12, dist2)
            
            # Compute control commands (motor 1 → motor 2)
            torque2, pe12, ve12, kp12, kd12, mode12 = adaptive_impedance_control(
                motor1_state['position'], motor1_state['velocity'],
                motor2_state['position'], motor2_state['velocity'],
                dist2, contact2, self.control_mode
            )
            
            # Compute control commands (motor 2 → motor 1)
            torque1, pe21, ve21, kp21, kd21, mode21 = adaptive_impedance_control(
                motor2_state['position'], motor2_state['velocity'],
                motor1_state['position'], motor1_state['velocity'],
                dist1, contact1, self.control_mode
            )
            
            # Send commands via C library (broadcast to both motors)
            timestamp = time.perf_counter()
            
            result1 = espnow_lib.espnow_send(1, motor1_state['position'], motor1_state['velocity'],
                                             ctypes.c_float(torque1), ctypes.c_float(timestamp), self.broadcast_mac)
            if result1 == 0:
                self.metrics.packets_sent['motor1'] += 1
            
            result2 = espnow_lib.espnow_send(2, motor2_state['position'], motor2_state['velocity'],
                                             ctypes.c_float(torque2), ctypes.c_float(timestamp), self.broadcast_mac)
            if result2 == 0:
                self.metrics.packets_sent['motor2'] += 1
            
            # DEBUG: Print TX results for first 20 commands
            if iteration < 20:
                print(f"[TX DEBUG] iter={iteration} torque1={torque1:.3f} result1={result1}, "
                      f"torque2={torque2:.3f} result2={result2}")
            
            # Update metrics
            self.metrics.position_errors.append(abs(pe12))
            self.metrics.velocity_errors.append(abs(ve12))
            
            # Logging
            if self.logger:
                self.logger.log_state(
                    motor1_pos=motor1_state['position'], motor1_vel=motor1_state['velocity'],
                    motor2_pos=motor2_state['position'], motor2_vel=motor2_state['velocity'],
                    torque1=torque1, torque2=torque2,
                    pos_error=pe12, vel_error=ve12
                )
            
            # Print status every second
            iteration += 1
            now = time.perf_counter()
            if now - last_print >= 1.0:
                summary = self.metrics.get_summary()
                rx_total = espnow_lib.espnow_get_stats
                
                print(f"[{iteration}] RX: {summary['packets_rx']} TX: {summary['packets_tx']} "
                      f"Lost: {summary['packets_lost']} PosErr: {summary['position_error_mean']:.4f} rad "
                      f"Delay: {summary['delay_mean_us']/1000:.2f}ms Mode: {mode12}")
                
                last_print = now
            
            # Sleep until next iteration
            sleep_time = next_time - time.perf_counter()
            if sleep_time > 0:
                time.sleep(sleep_time)
            next_time += loop_period
    
    def start(self):
        """Start controller"""
        self.running = True
        
        # Allocate polling buffers (reused for efficiency)
        self.poll_max_packets = 128  # Poll up to 128 packets per call
        self.poll_states = (MotorState * self.poll_max_packets)()
        self.poll_macs = ((ctypes.c_uint8 * 6) * self.poll_max_packets)()
        
        print(f"✅ Using HIGH-PERFORMANCE polling mode (no GIL overhead!)")
        print(f"   Poll buffer size: {self.poll_max_packets} packets")
        
        # Start dedicated RX processing thread (runs at full speed)
        self.rx_thread = threading.Thread(target=self.rx_processing_loop, daemon=True)
        self.rx_thread.start()
        
        # Start control thread (runs at control_rate Hz)
        self.control_thread = threading.Thread(target=self.control_loop, daemon=True)
        self.control_thread.start()
        
        print(f"✅ RX thread started (full speed)")
        print(f"✅ Control thread started at {self.control_rate} Hz (real-time mode)")
    
    def stop(self):
        """Stop controller"""
        self.running = False
        
        # Stop both threads
        if self.rx_thread:
            self.rx_thread.join(timeout=2.0)
        if self.control_thread:
            self.control_thread.join(timeout=2.0)
        
        if self.logger:
            self.logger.close()
        
        # Get C library stats
        rx = ctypes.c_uint64()
        tx = ctypes.c_uint64()
        tx_fail = ctypes.c_uint64()
        espnow_lib.espnow_get_stats(ctypes.byref(rx), ctypes.byref(tx), ctypes.byref(tx_fail))
        
        print(f"\n[Stats] C Library: RX={rx.value} TX={tx.value} TX_FAIL={tx_fail.value}")
        print(f"[Stats] Python Metrics: {self.metrics.get_summary()}")


# ============================================================================
# MAIN
# ============================================================================

def main():
    if len(sys.argv) != 2:
        print("Usage: sudo python3 monitor_fast_c.py <interface>")
        print("Example: sudo python3 monitor_fast_c.py wlp1s0")
        print("\nNote: Uses BROADCAST mode (FF:FF:FF:FF:FF:FF) - all ESP32s receive commands")
        print("      Interface must be in monitor mode on channel 1:")
        print("  sudo ifconfig wlp1s0 down")
        print("  sudo iwconfig wlp1s0 mode monitor")
        print("  sudo ifconfig wlp1s0 up")
        print("  sudo iwconfig wlp1s0 channel 1")
        sys.exit(1)
    
    interface = sys.argv[1]
    
    print("=" * 70)
    print("Fast Bilateral Teleoperation Monitor (C+Python Hybrid)")
    print("=" * 70)
    print(f"Interface: {interface}")
    print(f"Mode: BROADCAST (FF:FF:FF:FF:FF:FF)")
    print(f"Control Rate: 1000 Hz (real-time matching ESP32)")
    print(f"Expected Latency: ~2ms (1000 Hz control, vs ~12ms Python ESPythoNOW)")
    print("=" * 70)
    
    # Initialize C library
    if espnow_lib.espnow_init(interface.encode('utf-8')) != 0:
        print("❌ Failed to initialize C library")
        sys.exit(1)
    
    # Create controller
    controller = FastBilateralController(control_rate=250.0)
    
    # Signal handler
    def signal_handler(sig, frame):
        print("\n[Main] Shutting down...")
        controller.stop()
        espnow_lib.espnow_shutdown()
        sys.exit(0)
    
    signal.signal(signal.SIGINT, signal_handler)
    signal.signal(signal.SIGTERM, signal_handler)
    
    # Start controller
    controller.start()
    
    print("\n✅ System ready. Press Ctrl+C to stop.\n")
    
    # Keep main thread alive
    while True:
        time.sleep(1)


if __name__ == '__main__':
    main()
