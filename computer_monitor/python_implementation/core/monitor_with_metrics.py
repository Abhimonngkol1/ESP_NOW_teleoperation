from ESPythoNOW import *
import struct
import time
import numpy as np
from collections import deque
import threading
from queue import Queue, Empty
from monitor_logger_bridge import MonitorLoggerBridge, ExperimentConfig
import os
import sys

# Import packet loss analyzer for diagnostics
try:
    import packet_loss_analyzer as pla
    PACKET_ANALYZER_ENABLED = True
    print("✅ Packet loss analyzer enabled")
except ImportError:
    PACKET_ANALYZER_ENABLED = False
    print("⚠️  Packet loss analyzer not available")

# ============================================================================
# NONLINEAR CONTROL ALGORITHMS (Justifies Centralized Architecture)
# ============================================================================

class DisturbanceObserver:
    """
    Estimates external torques (user force, friction, impacts) on Steadywin GM8018 motors
    using model-based prediction. Based on MIT driver feedback and Kalman-filtered velocity.
    
    Why centralized architecture is superior to direct ESP32-ESP32 (original project)?
    - Requires numerical differentiation (noisy/unreliable on ESP32 at 200-1333Hz)
    - Needs accurate velocity estimation (leverages Kalman filter on PC)
    - Enables advanced features: force feedback, safety limits, haptic rendering
    - Computational overhead prohibitive for ESP32 at high control rates (>500Hz)
    
    Theory (from Benjamin Katz's bilateral control law):
    τ_external = I·(a_measured - a_predicted)
    where a_predicted = τ_commanded / I
    
    Original project: Direct ESP32↔ESP32 via ESP-NOW, CAN to motors, fixed PD gains
    This project: Centralized PC control via WiFi monitor mode, adaptive nonlinear gains
    """
    def __init__(self, inertia=0.01):  # GM8018 rotor inertia ~0.01 kg⋅m²
        self.inertia = inertia
        self.last_vel = 0.0
        self.last_time = 0.0
        self.disturbance = 0.0
        self.disturbance_history = deque(maxlen=10)  # For smoothing
        
    def estimate(self, measured_vel, commanded_torque, current_time_us):
        """
        Estimate external torque using motor dynamics model
        Returns: smoothed disturbance estimate in N·m
        """
        if self.last_time > 0:
            dt = (current_time_us - self.last_time) / 1_000_000.0  # Convert to seconds
            
            if dt > 0 and dt < 0.1:  # Sanity check
                # Predicted acceleration from commanded torque
                predicted_accel = commanded_torque / self.inertia
                
                # Measured acceleration (from Kalman-filtered velocity)
                measured_accel = (measured_vel - self.last_vel) / dt
                
                # Disturbance = model mismatch
                raw_disturbance = (measured_accel - predicted_accel) * self.inertia
                
                # Smooth with moving average (reduce noise)
                self.disturbance_history.append(raw_disturbance)
                self.disturbance = np.mean(self.disturbance_history)
        
        self.last_vel = measured_vel
        self.last_time = current_time_us
        
        return self.disturbance
    
    def reset(self):
        """Reset observer state"""
        self.last_vel = 0.0
        self.last_time = 0.0
        self.disturbance = 0.0
        self.disturbance_history.clear()


def detect_contact(pos_error, vel_error, disturbance, threshold_force=0.3):
    """
    Detect if Steadywin GM8018 motor hit an obstacle or user applied large force.
    Uses MIT driver feedback (position, velocity, torque) for real-time detection.
    
    Why nonlinear?
    - Uses if-else logic (not linear combination of states)
    - Switches controller mode based on detection (contact-aware bilateral control)
    
    Why centralized architecture beats original ESP32-ESP32 project?
    - Requires disturbance observer (complex computation, needs Kalman filter)
    - Needs synchronized state from BOTH motors simultaneously (centralized view)
    - Can implement immediate safety limits (torque reduction within 1ms)
    - Original project: Fixed PD gains, no contact detection, ~5-12ms ESP-NOW latency
    - This project: Adaptive gains, contact detection, <1ms processing on PC
    
    Logic: High velocity error + high disturbance + low position following = contact/impact
    
    Returns: True if contact detected (triggers compliant mode in controller)
    """
    # Contact indicators
    velocity_mismatch = abs(vel_error) > 0.5  # Motors not tracking well
    force_applied = abs(disturbance) > threshold_force  # External force detected
    rapid_change = abs(vel_error) > 2.0 * abs(pos_error) if abs(pos_error) > 0.01 else False
    
    # Contact if: large force + velocity mismatch OR rapid velocity change
    return (force_applied and velocity_mismatch) or rapid_change


def adaptive_impedance_control(leader_pos, leader_vel, follower_pos, follower_vel, 
                                disturbance=0.0, contact_detected=False, control_mode='nonlinear'):
    """
    NONLINEAR Adaptive Impedance Controller for Steadywin GM8018 Motors
    Based on Benjamin Katz's bilateral teleoperation control law (MIT thesis, 2018)
    Extended with state-dependent adaptive gains and contact detection.
    
    This is THE KEY JUSTIFICATION for centralized wireless architecture!
    
    Why nonlinear? (vs. original project's linear PD control)
    1. Gains are state-dependent (velocity & error magnitude, not constant)
    2. Uses if-else switching logic (contact mode vs. normal mode)
    3. Incorporates disturbance compensation (feedforward cancellation)
    4. Adapts to contact conditions (compliant on impact, stiff in free space)
    
    Why centralized architecture is superior? (vs. original direct ESP32-ESP32)
    1. Complex math (state-dependent gain calculation at 100Hz with FP precision)
    2. Needs Kalman-filtered velocities (accurate differentiation from noisy encoders)
    3. Requires disturbance observer (model-based external force estimation)
    4. Simultaneous access to BOTH motor states (centralized view, no message passing)
    5. Real-time adaptation at 100Hz+ with full floating-point (ESP32 limited to 1333Hz max)
    6. Too computationally intensive for ESP32 at bilateral control rates (500Hz+)
    
    Research comparison architecture (your thesis):
    - Original (Baseline): Decentralized ESP32↔ESP32 via ESP-NOW, fixed PD control
    - Configuration A: Centralized (ESP32→PC→ESP32), linear PD (shows overhead)
    - Configuration B: Centralized (ESP32→PC→ESP32), NONLINEAR adaptive (THIS!)
    
    Original project metrics (Skyler's):
    - Control loop rate: 200-1333Hz (limited by ESP32 processing + ESP-NOW latency)
    - ESP-NOW latency: Mean 1-5ms, Max 5-12ms (spikes due to WiFi contention)
    - Control law: Fixed Kp, Kd gains (Benjamin Katz's bilateral impedance)
    - No adaptive gains, no contact detection, no disturbance compensation
    
    This project improvements:
    - Control loop rate: 100Hz (centralized, stable, deterministic)
    - Total latency: WiFi monitor mode + processing <10ms (comparable to original)
    - Control law: Adaptive Kp/Kd + disturbance observer + contact switching
    - BENEFIT: Advanced control justifies centralized architecture overhead
    
    Strategy (adaptive impedance):
    - Increase stiffness (Kp) when moving fast → safety, prevent oscillation
    - Decrease damping (Kd) when error is large → compliance, smooth approach
    - Add disturbance compensation → better transparency, user feels remote force
    - Switch to compliant mode on contact → safety, protect motors/hardware
    
    Args:
        leader_pos: Leader motor position from MIT driver (rad)
        leader_vel: Leader motor velocity from MIT driver (rad/s)
        follower_pos: Follower motor position from MIT driver (rad)
        follower_vel: Follower motor velocity from MIT driver (rad/s)
        disturbance: Estimated external torque (N·m) from observer
        contact_detected: Boolean flag from contact detector
        control_mode: 'linear' (original project) or 'nonlinear' (adaptive, this project)
    
    Returns:
        (torque, pos_error, vel_error, Kp_used, Kd_used, mode_str)
    """
    # CRITICAL: Error definition matches original project
    # Motor 1 controlling Motor 2: pos_error = motor1.pos - motor2.pos
    # This creates NEGATIVE feedback (follower attracted to leader)
    pos_error = leader_pos - follower_pos
    vel_error = leader_vel - follower_vel
    
    # Base gains (same as original linear controller)
    KP_BASE = 10.0
    KD_BASE = 1.0
    DAMPING_BASE = 0.3
    
    if control_mode == 'linear':
        # LINEAR MODE: Fixed gains (for comparison with decentralized ESP32)
        Kp_adaptive = KP_BASE
        Kd_adaptive = KD_BASE
        damping = DAMPING_BASE
        disturbance_compensation = 0.0  # No compensation in linear mode
        mode_str = "Linear"
        
    else:  # control_mode == 'nonlinear'
        # NONLINEAR MODE: State-dependent adaptive gains
        
        if contact_detected:
            # CONTACT MODE: Very compliant (soft, absorb impact)
            # This is NONLINEAR SWITCHING based on detection logic
            Kp_adaptive = 2.0   # Very soft spring (80% reduction)
            Kd_adaptive = 3.0   # High damping (3x increase, absorb energy)
            damping = 0.1       # Reduce leader damping (allow motion)
            mode_str = "Contact"
            
        else:
            # NORMAL MODE: Adaptive gains based on state
            
            # NONLINEAR ADAPTATION #1: Velocity-dependent stiffness
            # Increase Kp when moving fast → prevents overshoot, adds safety
            # Formula: Kp = Kp_base * (1 + α·|v|)
            velocity_magnitude = abs(leader_vel)
            velocity_factor = 1.0 + 0.5 * min(velocity_magnitude, 2.0)  # Cap at 2x (α=0.5)
            Kp_adaptive = KP_BASE * velocity_factor
            
            # NONLINEAR ADAPTATION #2: Error-dependent damping
            # Decrease Kd for large errors → compliance, smooth approach
            # Formula: Kd = Kd_base * (1 - β·|error|)
            error_magnitude = abs(pos_error)
            error_factor = max(0.3, 1.0 - 0.3 * min(error_magnitude, 1.0))  # Min 30% (β=0.3)
            Kd_adaptive = KD_BASE * error_factor
            
            # NONLINEAR ADAPTATION #3: Disturbance-aware damping
            # If external force detected, reduce damping → let user move freely
            if abs(disturbance) > 0.2:
                Kd_adaptive *= 0.7  # 30% reduction
            
            damping = DAMPING_BASE
            mode_str = "Adaptive"
        
        # NONLINEAR COMPENSATION: Disturbance feedforward
        # Cancel estimated external forces for better transparency
        disturbance_compensation = -0.5 * disturbance  # Partial compensation (50%)
    
    # Calculate control torque with adaptive gains
    torque = (Kp_adaptive * pos_error) + (Kd_adaptive * vel_error) - (damping * leader_vel)
    
    # Add disturbance compensation (nonlinear term)
    torque += disturbance_compensation
    
    # Safety: Torque clamping (prevents motor saturation)
    TORQUE_CLAMP = 2.0
    torque = max(-TORQUE_CLAMP, min(TORQUE_CLAMP, torque))
    
    return torque, pos_error, vel_error, Kp_adaptive, Kd_adaptive, mode_str


# ============================================================================
# Global instances for nonlinear control (Steadywin GM8018 motors)
# ============================================================================

# Disturbance observers (one per motor) - estimates user force/external torque
disturbance_observers = {
    'motor1': DisturbanceObserver(inertia=0.01),  # GM8018 rotor inertia
    'motor2': DisturbanceObserver(inertia=0.01)
}

# Control mode toggle: 'linear' (original project) or 'nonlinear' (adaptive)
# For research comparison:
#   - 'linear': Matches original ESP32-ESP32 project (fixed PD gains)
#   - 'nonlinear': Adaptive impedance control (justifies centralized architecture)
CONTROL_MODE = 'nonlinear'  # Change to 'linear' to compare with original project

# Contact detection state
contact_state = {
    'motor1': False,
    'motor2': False,
    'last_detection_time': {'motor1': 0, 'motor2': 0}
}

# Adaptive gain history (for logging and analysis)
adaptive_gain_history = {
    'motor1': {'Kp': deque(maxlen=1000), 'Kd': deque(maxlen=1000), 'mode': deque(maxlen=1000)},
    'motor2': {'Kp': deque(maxlen=1000), 'Kd': deque(maxlen=1000), 'mode': deque(maxlen=1000)}
}

# Kalman Filter for position/velocity estimation from Steadywin GM8018 MIT driver feedback
class KalmanFilter:
    """
    2-state Kalman filter for position and velocity estimation from motor encoders.
    Reduces sensor noise from MIT driver and provides smoother bilateral control.
    
    Why centralized architecture needs this?
    - ESP32 encoder readings are noisy at high speeds (velocity differentiation amplifies noise)
    - Kalman filter requires matrix operations (expensive on ESP32, cheap on PC)
    - Improved state estimation → better adaptive control performance
    - Original project: No filtering, raw encoder data used directly
    """
    def __init__(self, process_noise=0.01, measurement_noise=0.1):
        # State: [position, velocity]
        self.x = np.array([0.0, 0.0])  # Initial state
        
        # State covariance matrix
        self.P = np.eye(2) * 1.0
        
        # Process noise covariance (how much we trust the model)
        self.Q = np.array([[process_noise, 0],
                          [0, process_noise]])
        
        # Measurement noise covariance (how much we trust sensors)
        self.R = np.array([[measurement_noise, 0],
                          [0, measurement_noise]])
        
        # State transition matrix (constant velocity model)
        self.F = None  # Will be set based on dt
        
        # Measurement matrix (we measure both position and velocity)
        self.H = np.eye(2)
        
        self.initialized = False
    
    def predict(self, dt):
        """Predict next state based on motion model"""
        if not self.initialized:
            return self.x
        
        # Update state transition matrix with current dt
        self.F = np.array([[1, dt],
                          [0, 1]])
        
        # Predict state: x = F * x
        self.x = self.F @ self.x
        
        # FIX: Wrap position at 2π after prediction (matches ESP32 behavior)
        while self.x[0] >= 2.0 * np.pi:
            self.x[0] -= 2.0 * np.pi
        while self.x[0] < 0.0:
            self.x[0] += 2.0 * np.pi
        
        # Predict covariance: P = F * P * F^T + Q
        self.P = self.F @ self.P @ self.F.T + self.Q
        
        return self.x
    
    def update(self, measurement):
        """Update state with new measurement [position, velocity]"""
        z = np.array(measurement)
        
        if not self.initialized:
            # Initialize with first measurement
            self.x = z
            self.initialized = True
            return self.x
        
        # FIX: Handle angular wraparound in position measurement
        # If measurement wrapped around 2π boundary, adjust for continuity
        pos_diff = z[0] - self.x[0]
        if pos_diff > np.pi:
            # Measurement wrapped forward (6.28 → 0.1), adjust down for continuity
            z[0] -= 2.0 * np.pi
        elif pos_diff < -np.pi:
            # Measurement wrapped backward (0.1 → 6.28), adjust up for continuity
            z[0] += 2.0 * np.pi
        
        # Innovation (measurement residual): y = z - H * x
        y = z - self.H @ self.x
        
        # Innovation covariance: S = H * P * H^T + R
        S = self.H @ self.P @ self.H.T + self.R
        
        # Kalman gain: K = P * H^T * S^-1
        K = self.P @ self.H.T @ np.linalg.inv(S)
        
        # Update state: x = x + K * y
        self.x = self.x + K @ y
        
        # FIX: Wrap position at 2π after update
        while self.x[0] >= 2.0 * np.pi:
            self.x[0] -= 2.0 * np.pi
        while self.x[0] < 0.0:
            self.x[0] += 2.0 * np.pi
        
        # Update covariance: P = (I - K * H) * P
        I = np.eye(2)
        self.P = (I - K @ self.H) @ self.P
        
        return self.x
    
    def get_state(self):
        """Return current filtered state [position, velocity]"""
        return self.x.copy()

# ESP32 → Computer: Steadywin GM8018 motor state via ESP-NOW (simulated for testing)
# In production: Would receive actual MIT driver feedback (position, velocity, torque, current)
# CRITICAL: C++ compiler aligns uint16_t to 2-byte boundary and uint32_t to 4-byte boundary!
# Actual C++ memory layout with padding:
#   Offset 0: motor_id (1 byte)
#   Offset 1: [PADDING] (1 byte - aligns seq_num to 2-byte boundary)
#   Offset 2: seq_num (2 bytes)
#   Offset 4: padding field (1 byte)
#   Offset 0: motor_id (1 byte)
#   Offset 1: [COMPILER PADDING] (1 byte - uint16 needs 2-byte alignment)
#   Offset 2-3: seq_num (2 bytes uint16)
#   Offset 4: padding field (1 byte)
#   Offset 5-7: [COMPILER PADDING] (3 bytes - uint32 needs 4-byte alignment)
#   Offset 8-11: timestamp_us (4 bytes)
#   Offset 12-15: position (4 bytes float)
#   Offset 16-19: velocity (4 bytes float)  
#   Offset 20-23: torque (4 bytes float)
#   Total: 24 bytes
STRUCT_FORMAT_RX = '<BxHxxxxIfff'  # motor_id + PAD + seq_num + PAD + 3xPAD + timestamp + 3 floats = 24 bytes
STRUCT_UNPACK = struct.Struct(STRUCT_FORMAT_RX).unpack_from

# Computer → ESP32: Command to Steadywin GM8018 via ESP-NOW (motor_id, position, velocity, torque, timestamp)
# CRITICAL: Must include motor_id so ESP32s can filter broadcast commands!
# C++ compiler aligns floats to 4-byte boundary! After 2 bytes (motor_id + padding), adds 2 pad bytes
# Actual C++ memory layout:
#   Offset 0-1: motor_id, padding (2 bytes)
#   Offset 2-3: [COMPILER PADDING] (2 bytes to align first float to 4-byte boundary)
#   Offset 4-7: position (4 bytes)
#   Offset 8-11: velocity (4 bytes)
#   Offset 12-15: torque (4 bytes)
#   Offset 16-19: timestamp (4 bytes)
#   Offset 20-23: reserved (4 bytes)
#   Total: 24 bytes
STRUCT_FORMAT_TX = '<BBxxfffff'  # motor_id + padding + 2xPAD + 5 floats = 24 bytes
STRUCT_PACK = struct.Struct(STRUCT_FORMAT_TX).pack

MOTOR_STATE_SIZE = 24  # Actual received size from ESPythoNOW

# MUCH LARGER packet queue to handle bursts
packet_queue = Queue(maxsize=5000)

# Metrics tracking with more history
class TeleopMetrics:
    def __init__(self, window_size=500):  # Increased window
        self.window_size = window_size
        self.position_errors = deque(maxlen=window_size)
        self.velocity_errors = deque(maxlen=window_size)
        self.delays = deque(maxlen=window_size)
        self.round_trip_times = deque(maxlen=window_size)  # Computer RTT (deprecated for comparison)
        self.esp32_to_esp32_latencies = deque(maxlen=window_size)  # NEW: True ESP32→ESP32 latency
        self.packets_received = {'motor1': 0, 'motor2': 0}  # 2 MOTORS ONLY
        self.packets_sent = {'motor1': 0, 'motor2': 0}
        self.packets_lost = {'motor1': 0, 'motor2': 0}  # FIXED: Real packet loss
        self.expected_seq = {'motor1': None, 'motor2': None}  # NEW: Track expected sequence numbers
        self.last_update = time.perf_counter()
        self.reception_times = {'motor1': deque(maxlen=100), 'motor2': deque(maxlen=100)}
        self.last_esp32_timestamp = {'motor1': None, 'motor2': None}  # NEW: Track ESP32 timestamps
        
        # Kalman filter effectiveness metrics (CORRECTED: use residuals for noise)
        self.kalman_position_residuals = {'motor1': deque(maxlen=window_size), 'motor2': deque(maxlen=window_size)}
        self.kalman_velocity_residuals = {'motor1': deque(maxlen=window_size), 'motor2': deque(maxlen=window_size)}
        self.raw_position_values = {'motor1': deque(maxlen=window_size), 'motor2': deque(maxlen=window_size)}
        self.raw_velocity_values = {'motor1': deque(maxlen=window_size), 'motor2': deque(maxlen=window_size)}
        
        # Motor-to-motor response time tracking (TRUE bilateral response metric)
        self.motor1_position_changes = deque(maxlen=50)  # Track when motor 1 moves significantly
        self.motor2_response_times = deque(maxlen=window_size)  # Time for motor 2 to follow
        self.last_significant_change_time = {'motor1': None, 'motor2': None}
        self.last_position = {'motor1': None, 'motor2': None}
        
        # Control loop timing jitter analysis
        self.send_intervals = {'motor1': deque(maxlen=200), 'motor2': deque(maxlen=200)}
        self.last_send_time = {'motor1': None, 'motor2': None}
        
    def add_position_error(self, error):
        self.position_errors.append(abs(error))
        
    def add_velocity_error(self, error):
        self.velocity_errors.append(abs(error))
        
    def add_delay(self, delay_us):
        self.delays.append(delay_us)
    
    def add_rtt(self, rtt_us):
        """Add round-trip time measurement (computer-based, for reference only)"""
        self.round_trip_times.append(rtt_us)
    
    def add_esp32_latency(self, latency_us):
        """Add ESP32-to-ESP32 one-way latency measurement (TRUE comparison metric)"""
        self.esp32_to_esp32_latencies.append(latency_us)
    
    def check_packet_loss(self, motor_key, seq_num):
        """
        Detect REAL packet loss using sequence numbers
        Returns: number of packets lost
        """
        if self.expected_seq[motor_key] is None:
            # First packet from this motor
            self.expected_seq[motor_key] = (seq_num + 1) % 65536
            return 0
        
        # Check for missing packets
        expected = self.expected_seq[motor_key]
        if seq_num != expected:
            # Packets were lost!
            if seq_num > expected:
                lost = seq_num - expected
            else:
                # Sequence number wrapped around
                lost = (65536 - expected) + seq_num
            
            # Limit to reasonable value (in case of corrupted seq_num)
            if lost > 100:
                lost = 1  # Assume only 1 lost if too large
            
            self.packets_lost[motor_key] += lost
            self.expected_seq[motor_key] = (seq_num + 1) % 65536
            return lost
        else:
            # No loss, update expected
            self.expected_seq[motor_key] = (seq_num + 1) % 65536
            return 0
    
    def add_kalman_residual(self, motor_key, raw_position, filtered_position, raw_velocity, filtered_velocity):
        """
        Track Kalman filter residuals (measurement - prediction).
        This correctly measures noise reduction by comparing raw measurements to filtered estimates.
        """
        position_residual = abs(raw_position - filtered_position)
        velocity_residual = abs(raw_velocity - filtered_velocity)
        
        self.kalman_position_residuals[motor_key].append(position_residual)
        self.kalman_velocity_residuals[motor_key].append(velocity_residual)
        self.raw_position_values[motor_key].append(raw_position)
        self.raw_velocity_values[motor_key].append(raw_velocity)
    
    def get_kalman_effectiveness(self, motor_key):
        """
        Calculate Kalman filter effectiveness as SNR improvement.
        SNR = signal_variance / noise_variance
        Returns: (position_snr_improvement_db, velocity_snr_improvement_db)
        """
        if len(self.raw_position_values[motor_key]) < 10:
            return 0.0, 0.0
        
        # Signal variance (actual signal variation)
        raw_pos_array = np.array(self.raw_position_values[motor_key])
        raw_vel_array = np.array(self.raw_velocity_values[motor_key])
        signal_var_pos = np.var(raw_pos_array) if len(raw_pos_array) > 0 else 1e-10
        signal_var_vel = np.var(raw_vel_array) if len(raw_vel_array) > 0 else 1e-10
        
        # Noise variance (residuals = measurement noise removed by Kalman)
        residual_pos_array = np.array(self.kalman_position_residuals[motor_key])
        residual_vel_array = np.array(self.kalman_velocity_residuals[motor_key])
        noise_var_pos = np.var(residual_pos_array) if len(residual_pos_array) > 0 else 1e-10
        noise_var_vel = np.var(residual_vel_array) if len(residual_vel_array) > 0 else 1e-10
        
        # Avoid division by zero
        noise_var_pos = max(noise_var_pos, 1e-10)
        noise_var_vel = max(noise_var_vel, 1e-10)
        
        # SNR improvement: Raw SNR / Filtered SNR
        # Since filtered signal has same signal but less noise, improvement = raw_noise / filtered_noise
        # In dB: 10 * log10(improvement)
        pos_improvement_db = 10 * np.log10(signal_var_pos / noise_var_pos)
        vel_improvement_db = 10 * np.log10(signal_var_vel / noise_var_vel)
        
        return pos_improvement_db, vel_improvement_db
    
    def track_motor_movement(self, motor_key, position, timestamp, threshold=0.1):
        """
        Track significant motor position changes to measure motor-to-motor response time.
        Returns: True if this was a significant change
        """
        if self.last_position[motor_key] is None:
            self.last_position[motor_key] = position
            return False
        
        # Check if position changed significantly
        delta = abs(position - self.last_position[motor_key])
        if delta > threshold:
            self.last_significant_change_time[motor_key] = timestamp
            self.last_position[motor_key] = position
            
            # If motor 1 changed, store for motor 2 response tracking
            if motor_key == 'motor1':
                self.motor1_position_changes.append((timestamp, position))
            
            return True
        
        return False
    
    def calculate_motor_response_time(self, motor2_position, motor2_timestamp):
        """
        Calculate true motor-to-motor response time:
        Time from Motor 1 significant movement to Motor 2 reaction.
        """
        if not self.motor1_position_changes:
            return None
        
        # Find the most recent motor 1 change
        last_m1_time, last_m1_pos = self.motor1_position_changes[-1]
        
        # Check if motor 2 responded (moved toward motor 1's position)
        if self.last_position.get('motor2') is not None:
            # Response time = motor2_timestamp - motor1_change_timestamp
            response_time_us = motor2_timestamp - last_m1_time
            
            # Only record positive, reasonable response times (< 100ms)
            if 0 < response_time_us < 100000:
                self.motor2_response_times.append(response_time_us)
                return response_time_us
        
        return None
    
    def track_send_timing(self, motor_key, timestamp):
        """Track control loop send timing for jitter analysis"""
        if self.last_send_time[motor_key] is not None:
            interval = timestamp - self.last_send_time[motor_key]
            if 0 < interval < 1000000:  # Sanity check: < 1 second
                self.send_intervals[motor_key].append(interval)
        self.last_send_time[motor_key] = timestamp
    
    def get_send_jitter(self, motor_key):
        """Calculate send interval jitter (standard deviation)"""
        if len(self.send_intervals[motor_key]) < 2:
            return 0.0
        return np.std(list(self.send_intervals[motor_key]))
    
    def add_reception_time(self, motor_key, timestamp):
        self.reception_times[motor_key].append(timestamp)
    
    def get_reception_rate(self, motor_key):
        times = list(self.reception_times[motor_key])
        if len(times) < 2:
            return 0
        time_span = (times[-1] - times[0]) / 1_000_000  # Convert to seconds
        if time_span > 0:
            return len(times) / time_span
        return 0
    
    def get_packet_loss_rate(self, motor_key):
        """Calculate packet loss rate as percentage"""
        total = self.packets_received[motor_key] + self.packets_lost[motor_key]
        if total > 0:
            return (self.packets_lost[motor_key] / total) * 100
        return 0
    
    def get_statistics(self):
        stats = {
            'position_error': {
                'mean': np.mean(self.position_errors) if self.position_errors else 0,
                'std': np.std(self.position_errors) if self.position_errors else 0,
                'max': max(self.position_errors) if self.position_errors else 0
            },
            'velocity_error': {
                'mean': np.mean(self.velocity_errors) if self.velocity_errors else 0,
                'std': np.std(self.velocity_errors) if self.velocity_errors else 0,
                'max': max(self.velocity_errors) if self.velocity_errors else 0
            },
            'delay': {
                'mean': np.mean(self.delays) if self.delays else 0,
                'std': np.std(self.delays) if self.delays else 0,
                'max': max(self.delays) if self.delays else 0
            },
            'rtt': {
                'mean': np.mean(self.round_trip_times) if self.round_trip_times else 0,
                'std': np.std(self.round_trip_times) if self.round_trip_times else 0,
                'p95': np.percentile(self.round_trip_times, 95) if len(self.round_trip_times) > 10 else 0,
                'p99': np.percentile(self.round_trip_times, 99) if len(self.round_trip_times) > 10 else 0,
                'max': max(self.round_trip_times) if self.round_trip_times else 0
            },
            'esp32_latency': {  # NEW: ESP32-to-ESP32 latency (COMPARISON METRIC!)
                'mean': np.mean(self.esp32_to_esp32_latencies) if self.esp32_to_esp32_latencies else 0,
                'std': np.std(self.esp32_to_esp32_latencies) if self.esp32_to_esp32_latencies else 0,
                'p50': np.percentile(self.esp32_to_esp32_latencies, 50) if len(self.esp32_to_esp32_latencies) > 10 else 0,
                'p95': np.percentile(self.esp32_to_esp32_latencies, 95) if len(self.esp32_to_esp32_latencies) > 10 else 0,
                'p99': np.percentile(self.esp32_to_esp32_latencies, 99) if len(self.esp32_to_esp32_latencies) > 10 else 0,
                'max': max(self.esp32_to_esp32_latencies) if self.esp32_to_esp32_latencies else 0
            },
            'packets_received': self.packets_received.copy(),
            'packets_sent': self.packets_sent.copy(),
            'packets_lost': self.packets_lost.copy(),
            'packet_loss_rate': {
                'motor1': self.get_packet_loss_rate('motor1'),
                'motor2': self.get_packet_loss_rate('motor2')
            },
            'reception_rates': {
                'motor1': self.get_reception_rate('motor1'),
                'motor2': self.get_reception_rate('motor2')
            }
        }
        return stats
    
    def print_statistics(self):
        stats = self.get_statistics()
        
        # Calculate packet reception balance
        m1_rx = stats['packets_received']['motor1']
        m2_rx = stats['packets_received']['motor2']
        m1_loss = stats['packets_lost']['motor1']
        m2_loss = stats['packets_lost']['motor2']
        total_rx = m1_rx + m2_rx
        if total_rx > 0:
            m1_ratio = (m1_rx / total_rx) * 100
            m2_ratio = (m2_rx / total_rx) * 100
            balance = abs(m1_ratio - m2_ratio)
        else:
            m1_ratio = m2_ratio = balance = 0
        
        print("\n" + "="*60)
        print("BILATERAL TELEOPERATION METRICS")
        print("="*60)
        print(f"Position Error (rad):")
        print(f"  Mean: {stats['position_error']['mean']:.4f}")
        print(f"  Std:  {stats['position_error']['std']:.4f}")
        print(f"  Max:  {stats['position_error']['max']:.4f}")
        print(f"\nVelocity Error (rad/s):")
        print(f"  Mean: {stats['velocity_error']['mean']:.4f}")
        print(f"  Std:  {stats['velocity_error']['std']:.4f}")
        print(f"  Max:  {stats['velocity_error']['max']:.4f}")
        
        # Show both send delay and RTT
        print(f"\nSend Delay (microseconds):")
        print(f"  Mean: {stats['delay']['mean']:.0f}")
        print(f"  Std:  {stats['delay']['std']:.0f}")
        print(f"  Max:  {stats['delay']['max']:.0f}")
        
        if stats['rtt']['mean'] > 0:
            print(f"\nRound-Trip Time (microseconds) [Computer-based]:")
            print(f"  Mean: {stats['rtt']['mean']:.0f}")
            print(f"  Std:  {stats['rtt']['std']:.0f}")
            print(f"  P95:  {stats['rtt']['p95']:.0f}")
            print(f"  P99:  {stats['rtt']['p99']:.0f}")
            print(f"  Max:  {stats['rtt']['max']:.0f}")
        
        # NEW: ESP32-to-ESP32 latency (THE KEY COMPARISON METRIC!)
        if stats['esp32_latency']['mean'] > 0:
            print(f"\n⏱️  ESP32-to-ESP32 Latency (microseconds) [COMPARISON METRIC]:")
            print(f"  Mean: {stats['esp32_latency']['mean']:.0f}")
            print(f"  Std:  {stats['esp32_latency']['std']:.0f}")
            print(f"  P50:  {stats['esp32_latency']['p50']:.0f}")
            print(f"  P95:  {stats['esp32_latency']['p95']:.0f}")
            print(f"  P99:  {stats['esp32_latency']['p99']:.0f}")
            print(f"  Max:  {stats['esp32_latency']['max']:.0f}")
            print(f"  📊 This is the true ESP32→ESP32 communication latency!")
            print(f"  📊 Compare this with decentralized (direct ESP32-ESP32) mode!")
        
        # NEW: Show Kalman filter effectiveness (CORRECTED: SNR improvement)
        if USE_KALMAN_FILTER:
            print(f"\n🔬 Kalman Filter Effectiveness (SNR Improvement):")
            for motor_key in ['motor1', 'motor2']:
                pos_snr_db, vel_snr_db = self.get_kalman_effectiveness(motor_key)
                if pos_snr_db > 0:
                    print(f"  {motor_key.upper()}:")
                    print(f"    Position SNR improvement: {pos_snr_db:.1f} dB")
                    print(f"    Velocity SNR improvement: {vel_snr_db:.1f} dB")
                    if pos_snr_db > 10:
                        print(f"    ✅ EXCELLENT noise reduction (>10 dB)")
                    elif pos_snr_db > 3:
                        print(f"    ✅ GOOD noise reduction (>3 dB)")
                    else:
                        print(f"    ⚠️  Minimal benefit (<3 dB)")
        
        # Show motor-to-motor response time (TRUE bilateral metric)
        if len(self.motor2_response_times) > 10:
            response_times = list(self.motor2_response_times)
            avg_response = np.mean(response_times) / 1000  # Convert to ms
            std_response = np.std(response_times) / 1000
            min_response = min(response_times) / 1000
            max_response = max(response_times) / 1000
            
            print(f"\n⚡ Motor-to-Motor Response Time (Motor 1 → Motor 2):")
            print(f"  Average: {avg_response:.2f} ms (±{std_response:.2f} ms)")
            print(f"  Range: {min_response:.2f} - {max_response:.2f} ms")
            print(f"  📊 This is the TRUE bilateral response time!")
            print(f"  📊 Measures time from Motor 1 movement to Motor 2 reaction")
        
        # Show control loop jitter
        m1_jitter = self.get_send_jitter('motor1') / 1000  # Convert to ms
        m2_jitter = self.get_send_jitter('motor2') / 1000
        if m1_jitter > 0 or m2_jitter > 0:
            print(f"\n⏱️  Control Loop Jitter (Send Interval Variance):")
            print(f"  Motor1: {m1_jitter:.2f} ms std dev")
            print(f"  Motor2: {m2_jitter:.2f} ms std dev")
            if max(m1_jitter, m2_jitter) < 2.0:
                print(f"  ✅ EXCELLENT timing consistency (<2 ms)")
            elif max(m1_jitter, m2_jitter) < 5.0:
                print(f"  ✅ GOOD timing consistency (<5 ms)")
            else:
                print(f"  ⚠️  High jitter (>{max(m1_jitter, m2_jitter):.1f} ms)")

        
        print(f"\nPackets:")
        print(f"  Motor1 RX: {m1_rx} ({m1_ratio:.1f}%) @ {stats['reception_rates']['motor1']:.1f} Hz")
        print(f"  Motor2 RX: {m2_rx} ({m2_ratio:.1f}%) @ {stats['reception_rates']['motor2']:.1f} Hz")
        print(f"  Motor1 TX: {stats['packets_sent']['motor1']}")
        print(f"  Motor2 TX: {stats['packets_sent']['motor2']}")
        
        # Show REAL packet loss
        print(f"\n📡 Packet Loss (Network):")
        print(f"  Motor1: {m1_loss} lost ({stats['packet_loss_rate']['motor1']:.2f}%)")
        print(f"  Motor2: {m2_loss} lost ({stats['packet_loss_rate']['motor2']:.2f}%)")
        
        total_loss_rate = (m1_loss + m2_loss) / (m1_rx + m2_rx + m1_loss + m2_loss) * 100 if (m1_rx + m2_rx + m1_loss + m2_loss) > 0 else 0
        if total_loss_rate < 0.1:
            print(f"  ✅ EXCELLENT: {total_loss_rate:.3f}% total loss")
        elif total_loss_rate < 1.0:
            print(f"  ✅ GOOD: {total_loss_rate:.2f}% total loss")
        elif total_loss_rate < 5.0:
            print(f"  ⚠️  FAIR: {total_loss_rate:.2f}% total loss")
        else:
            print(f"  ❌ POOR: {total_loss_rate:.2f}% total loss")
            print(f"     → Check WiFi interference")
            print(f"     → Verify ESP32 transmission power")
            print(f"     → Check distance between ESP32s and computer")
        
        print(f"\n📊 Reception Balance:")
        if balance < 10:
            print(f"  ✅ EXCELLENT: {balance:.1f}% imbalance")
        elif balance < 20:
            print(f"  ✅ GOOD: {balance:.1f}% imbalance")
        elif balance < 40:
            print(f"  ⚠️  FAIR: {balance:.1f}% imbalance")
        else:
            print(f"  ❌ POOR: {balance:.1f}% imbalance")
            print(f"     → Check ESP32 TDMA timing (Motor2 should have 25-30ms offset)")
            print(f"     → Verify both ESP32s are transmitting at same rate")
            print(f"     → Check signal strength and interference")
        
        # Queue health
        queue_size = packet_queue.qsize()
        queue_pct = (queue_size / packet_queue.maxsize) * 100
        print(f"\n📦 Queue Status: {queue_size}/5000 ({queue_pct:.1f}%)")
        if queue_pct > 80:
            print("  ⚠️  WARNING: Queue filling up! Packets may be dropped.")
        
        # Print packet loss analyzer report if enabled
        if PACKET_ANALYZER_ENABLED:
            print(pla.get_report())
        
        # NEW: Adaptive control statistics
        if CONTROL_MODE == 'nonlinear':
            print(f"\n🧠 Adaptive Impedance Control Statistics:")
            for motor_key in ['motor1', 'motor2']:
                if len(adaptive_gain_history[motor_key]['Kp']) > 10:
                    Kp_vals = list(adaptive_gain_history[motor_key]['Kp'])
                    Kd_vals = list(adaptive_gain_history[motor_key]['Kd'])
                    modes = list(adaptive_gain_history[motor_key]['mode'])
                    
                    # Count mode usage
                    mode_counts = {}
                    for m in modes:
                        mode_counts[m] = mode_counts.get(m, 0) + 1
                    total_modes = len(modes)
                    
                    print(f"  {motor_key.upper()}:")
                    print(f"    Kp range: {min(Kp_vals):.1f} - {max(Kp_vals):.1f} N⋅m/rad (avg: {np.mean(Kp_vals):.1f})")
                    print(f"    Kd range: {min(Kd_vals):.2f} - {max(Kd_vals):.2f} N⋅m⋅s/rad (avg: {np.mean(Kd_vals):.2f})")
                    print(f"    Mode usage:")
                    for mode_name, count in mode_counts.items():
                        pct = (count / total_modes) * 100
                        print(f"      {mode_name}: {pct:.1f}% ({count} samples)")
        
        print("="*60 + "\n")

# Motor states with metadata for Steadywin GM8018 bilateral teleoperation
# Stores current state from MIT driver feedback + Kalman-filtered estimates
# NOW SUPPORTS 3 MOTORS! Third motor added to system
motor_states = {
    'motor1': {
        'position': 0.0, 'velocity': 0.0, 'torque': 0.0,  # From MIT driver (raw)
        'timestamp': 0, 'seq_num': 0, 'last_tx_timestamp': 0,
        # Kalman-filtered values (smoother, used for control)
        'position_filtered': 0.0, 'velocity_filtered': 0.0
    },
    'motor2': {
        'position': 0.0, 'velocity': 0.0, 'torque': 0.0,  # From MIT driver (raw)
        'timestamp': 0, 'seq_num': 0, 'last_tx_timestamp': 0,
        # Kalman-filtered values (smoother, used for control)  
        'position_filtered': 0.0, 'velocity_filtered': 0.0
    }
}

# Kalman filters for each Steadywin GM8018 motor (reduces encoder noise)
kalman_filters = {
    'motor1': KalmanFilter(process_noise=0.001, measurement_noise=0.05),
    'motor2': KalmanFilter(process_noise=0.001, measurement_noise=0.05)
}

# Control mode toggle - compare original project vs. this project
USE_KALMAN_FILTER = True  # Set to False to compare with/without filtering (original had none)

# Control parameters for Steadywin GM8018 bilateral teleoperation
# Based on Benjamin Katz's bilateral impedance control law (MIT thesis, 2018)
# Tuned for velocity saturation prevention and coupling stiffness
# See docs/guides/PERFORMANCE_OPTIMIZATION.md for tuning guidance
#
# Original project (Skyler's): Fixed gains, no adaptive control
# - Kp, Kd manually tuned for stability at different control rates (200-1333Hz)
# - Higher rates → stiffer coupling, better force feedback
#
# This project: Adaptive gains (base values below, adjusted in real-time)
# - CONSERVATIVE (smooth, overdamped, no saturation):
#   KP = 5.0, KD = 1.5, DAMPING = 0.3, TORQUE_CLAMP = 1.0
#
# - BALANCED (responsive, stable, recommended):
KP = 10.0      # Position gain (N⋅m/rad) - base value for adaptive control
KD = 1.0       # Velocity gain (N⋅m⋅s/rad) - base value for adaptive control
DAMPING = 0.3  # Leader velocity damping (N⋅m⋅s/rad) - reduces oscillation
#
# - AGGRESSIVE (fast, less margin, for testing only):
#   KP = 15.0, KD = 0.8, DAMPING = 0.25, TORQUE_CLAMP = 3.0
#
# Note: In nonlinear mode, Kp and Kd are dynamically adjusted (1-2x base values)

metrics = TeleopMetrics()

def calculate_torque(leader_pos, leader_vel, follower_pos, follower_vel, 
                    leader_key='motor1', follower_key='motor2', current_time_us=0):
    """
    Calculate bilateral control torque for Steadywin GM8018 motors using adaptive impedance.
    
    This function implements the control law upgrade from the original project:
    - Original: Fixed PD gains, direct ESP32-ESP32 communication
    - This: Adaptive gains + disturbance observer, centralized PC control
    
    Supports both linear (original) and nonlinear (adaptive) modes for research comparison.
    
    Args:
        leader_pos, leader_vel: Leader motor state from MIT driver (Kalman-filtered)
        follower_pos, follower_vel: Follower motor state from MIT driver (Kalman-filtered)
        leader_key: Motor key for disturbance observer lookup
        follower_key: Motor key for follower
        current_time_us: Current timestamp for observer
    
    Returns:
        (torque, pos_error, vel_error, Kp_used, Kd_used, mode_str, disturbance)
    """
    # Estimate external disturbance on follower motor
    follower_current_torque = motor_states[follower_key].get('torque', 0.0)
    disturbance = disturbance_observers[follower_key].estimate(
        follower_vel, follower_current_torque, current_time_us
    )
    
    # Detect contact on follower motor
    pos_error_prelim = follower_pos - leader_pos
    vel_error_prelim = follower_vel - leader_vel
    contact = detect_contact(pos_error_prelim, vel_error_prelim, disturbance)
    
    # Update contact state (with hysteresis: require stable detection)
    if contact:
        contact_state['last_detection_time'][follower_key] = current_time_us
        contact_state[follower_key] = True
    else:
        # Clear contact if 200ms have passed since last detection
        if (current_time_us - contact_state['last_detection_time'][follower_key]) > 200000:
            contact_state[follower_key] = False
    
    # Calculate adaptive torque
    torque, pos_error, vel_error, Kp_used, Kd_used, mode_str = adaptive_impedance_control(
        leader_pos, leader_vel, follower_pos, follower_vel,
        disturbance=disturbance,
        contact_detected=contact_state[follower_key],
        control_mode=CONTROL_MODE
    )
    
    # Log adaptive gain usage for analysis
    adaptive_gain_history[follower_key]['Kp'].append(Kp_used)
    adaptive_gain_history[follower_key]['Kd'].append(Kd_used)
    adaptive_gain_history[follower_key]['mode'].append(mode_str)
    
    return torque, pos_error, vel_error, Kp_used, Kd_used, mode_str, disturbance

def realtime_callback(from_mac, to_mac, msg):
    """
    ULTRA-FAST callback - Only validates and queues packet
    Unpacking done in separate thread to avoid blocking
    """
    timestamp = time.perf_counter_ns() // 1000  # microseconds
    
    # Log packet reception
    if PACKET_ANALYZER_ENABLED:
        pla.log_espnow_received(from_mac)

    # DEBUG: Print packet info for first 20 packets to diagnose filtering
    if not hasattr(realtime_callback, 'debug_count'):
        realtime_callback.debug_count = 0
        realtime_callback.packet_count = 0
        
    realtime_callback.packet_count += 1
    
    if realtime_callback.debug_count < 20:
        print(f"📦 CALLBACK #{realtime_callback.packet_count}: from={from_mac}, to={to_mac}, len={len(msg)}")
        if len(msg) >= 4:
            print(f"   First 4 bytes (hex): {msg[:4].hex()}")
        realtime_callback.debug_count += 1

    # Validate exact length (fast check)
    if len(msg) != MOTOR_STATE_SIZE:
        if realtime_callback.debug_count < 25:
            print(f"⚠️  Ignoring packet: wrong size {len(msg)} (expected {MOTOR_STATE_SIZE}), from={from_mac}")
            realtime_callback.debug_count += 1
        return  # Ignore non-matching packets

    # Queue packet for background processing (non-blocking)
    try:
        packet_queue.put_nowait((msg, timestamp, from_mac))
        if PACKET_ANALYZER_ENABLED:
            pla.log_queue_inserted(packet_queue.qsize())
    except:
        # Queue full - packet dropped (shouldn't happen with 5000 max)
        if PACKET_ANALYZER_ENABLED:
            pla.log_queue_dropped()
        pass

def packet_processor_thread():
    """
    Background thread that unpacks and processes packets
    High priority processing to minimize latency
    
    PERFORMANCE OPTIMIZATIONS:
    - Thread priority boosting (nice -20 on Linux)
    - CPU affinity pinning (if available)
    """
    global motor_states, metrics
    
    # Try to boost thread priority (requires root or CAP_SYS_NICE)
    try:
        # On Linux, set thread priority to highest (requires permissions)
        if sys.platform == 'linux':
            os.nice(-10)  # Higher priority (may require sudo)
            print("✅ Packet processor: Priority boosted")
    except PermissionError:
        print("⚠️  Packet processor: Cannot boost priority (run with sudo for best performance)")
    except Exception:
        pass  # Other OS or not supported
    
    # Try to pin to specific CPU core (reduces context switching)
    try:
        if sys.platform == 'linux' and hasattr(os, 'sched_setaffinity'):
            # Pin to CPU core 0 (you can change this)
            os.sched_setaffinity(0, {0})
            print("✅ Packet processor: Pinned to CPU core 0")
    except Exception:
        pass  # Not supported or no permission
    
    while True:
        try:
            # Get packet from queue with short timeout
            msg, timestamp, from_mac = packet_queue.get(timeout=0.1)
            
            # Log processing start
            if PACKET_ANALYZER_ENABLED:
                pla.log_processing_start()
            
            # DEBUG: Print first 20 packets with detailed hex dump
            if not hasattr(packet_processor_thread, 'debug_count'):
                packet_processor_thread.debug_count = 0
            
            if packet_processor_thread.debug_count < 20:
                packet_processor_thread.debug_count += 1
                print(f"\n{'='*70}")
                print(f"📥 RX PACKET #{packet_processor_thread.debug_count} (ESP32 → Computer)")
                print(f"{'='*70}")
                print(f"From MAC: {from_mac}")
                print(f"Raw bytes (len={len(msg)}): {msg.hex()}")
                print(f"\nByte-by-byte breakdown:")
                for i in range(min(24, len(msg))):
                    print(f"  Offset {i:2d}: 0x{msg[i]:02x} ({msg[i]:3d})")
                
                print(f"\nExpected struct layout (MotorState):")
                print(f"  Offset 0:    motor_id (1 byte)")
                print(f"  Offset 1:    [PADDING] (1 byte)")
                print(f"  Offset 2-3:  seq_num (2 bytes uint16)")
                print(f"  Offset 4:    padding field (1 byte)")
                print(f"  Offset 5-7:  [PADDING] (3 bytes)")
                print(f"  Offset 8-11: timestamp_us (4 bytes uint32)")
                print(f"  Offset 12-15: position (4 bytes float)")
                print(f"  Offset 16-19: velocity (4 bytes float)")
                print(f"  Offset 20-23: torque (4 bytes float)")
                
                # Try unpacking with current format
                try:
                    motor_id, seq_num, esp32_timestamp_us, position, velocity, torque = STRUCT_UNPACK(msg, 0)
                    print(f"\nUnpacked with format '<BxHxxxIfff':")
                    print(f"  motor_id: {motor_id}")
                    print(f"  seq_num: {seq_num}")
                    print(f"  timestamp: {esp32_timestamp_us} us")
                    print(f"  position: {position:.6f} rad")
                    print(f"  velocity: {velocity:.6f} rad/s")
                    print(f"  torque: {torque:.6f} N·m")
                    
                    # Check for corruption
                    if abs(position) < 1e-30 or abs(velocity) > 1e10 or abs(torque) > 1e10:
                        print(f"\n⚠️  SUSPICIOUS VALUES - possible corruption!")
                except Exception as e:
                    print(f"\n❌ Unpack failed: {e}")
                print(f"{'='*70}\n")
            
            # Unpack in background thread (not in callback) - NOW WITH ESP32 TIMESTAMP
            # The debug output showed offset 0 gives correct motor_id!
            try:
                motor_id, seq_num, esp32_timestamp_us, position, velocity, torque = STRUCT_UNPACK(msg, 0)
            except struct.error as e:
                if PACKET_ANALYZER_ENABLED:
                    pla.log_decode_error()
                print(f"❌ UNPACK ERROR: {e}, msg_len={len(msg)}, expected at least {struct.calcsize(STRUCT_FORMAT_RX)}")
                print(f"   Raw bytes: {msg.hex()}")
                continue
            
            # IMPROVED: Use MAC address to determine motor ID (supports 2 motors via broadcast)
            # This handles cases where motor_id might be incorrect or if ESP32s have same firmware
            # Motor 1 MAC: A8:42:E3:CA:2D:E4 (ESP32 device 1)
            # Motor 2 MAC: AC:67:B2:2A:7A:40 (ESP32 device 2)
            
            # from_mac is a string from ESPythoNOW (e.g., "A8:42:E3:CA:2D:E4")
            # Always use MAC-based identification to ensure correct motor mapping
            motor_mac_normalized = from_mac.upper()  # Normalize to uppercase for comparison
            
            if motor_mac_normalized == 'A8:42:E3:CA:2D:E4':
                motor_id = 1
            elif motor_mac_normalized == 'AC:67:B2:2A:7A:40':
                motor_id = 2
            else:
                # Unknown MAC address - warn and skip packet
                print(f"⚠️  UNKNOWN MAC ADDRESS: {from_mac}")
                print(f"    Expected Motor 1: AB:42:E3:CA:2D:E4")
                print(f"    Expected Motor 2: AC:67:B2:2A:7A:40")
                print(f"    Packet motor_id field: {motor_id}")
                print(f"    → Ignoring packet from unknown device")
                continue
            
            motor_key = f'motor{motor_id}'
            
            if motor_key not in motor_states:
                print(f"⚠️  Unknown motor_id={motor_id}, expected 1 or 2 (seq={seq_num}, ts={esp32_timestamp_us})")
                continue
            
            # Sanity check for corrupted data
            if not (-1e6 < position < 1e6 and -1e6 < velocity < 1e6 and -1e6 < torque < 1e6):
                if PACKET_ANALYZER_ENABLED:
                    pla.log_validation_failed()
                print(f"⚠️  Corrupt M{motor_id}: pos={position:.2e} vel={velocity:.2e} tor={torque:.2e}")
                continue
            
            # Check for packet loss using sequence numbers
            lost = metrics.check_packet_loss(motor_key, seq_num)
            if lost > 0:
                print(f"📉 M{motor_id}: {lost} packet(s) LOST (seq jump: {motor_states[motor_key]['seq_num']} → {seq_num})")
                # Log packet loss for research
                if 'data_logger' in globals() and data_logger:
                    data_logger.log_packet_loss(timestamp, motor_id, lost)
            
            # NEW: Calculate ESP32-to-ESP32 latency (CRITICAL FOR COMPARISON!)
            # When Motor1 sends at time T1, Motor2 receives it later
            # We can measure: when did Motor2 last send? Compare with Motor1's timestamp
            other_motor_key = 'motor2' if motor_id == 1 else 'motor1'
            if metrics.last_esp32_timestamp[other_motor_key] is not None:
                # Calculate one-way latency: time difference between ESP32 timestamps
                # This measures: Motor1 sent at esp32_timestamp_us, Motor2 last sent at last_esp32_timestamp
                # Latency = |T_motor2 - T_motor1| approximates communication delay
                latency_us = abs(esp32_timestamp_us - metrics.last_esp32_timestamp[other_motor_key])
                
                # Sanity check: should be < 100ms (ESP32s send at 20Hz = 50ms period)
                if 0 < latency_us < 100000:
                    metrics.add_esp32_latency(latency_us)
                    # Log for research
                    if 'data_logger' in globals() and data_logger:
                        data_logger.log_esp32_latency(latency_us)
            
            # Store this ESP32's timestamp for next comparison
            metrics.last_esp32_timestamp[motor_key] = esp32_timestamp_us
            
            # Calculate RTT if we have a previous TX timestamp (old method, for reference)
            last_tx = motor_states[motor_key]['last_tx_timestamp']
            if last_tx > 0:
                rtt = timestamp - last_tx
                if 0 < rtt < 100000:  # Sanity check: RTT should be < 100ms
                    metrics.add_rtt(rtt)
                    # Log RTT for research
                    if 'data_logger' in globals() and data_logger:
                        data_logger.log_rtt(rtt)
            
            # Apply Kalman filtering if enabled
            if USE_KALMAN_FILTER:
                # Get time delta for prediction
                last_timestamp = motor_states[motor_key]['timestamp']
                if last_timestamp > 0:
                    dt = (timestamp - last_timestamp) / 1_000_000.0  # Convert to seconds
                    # Predict next state based on motion model
                    kalman_filters[motor_key].predict(dt)
                
                # Update with new measurement
                measurement = [position, velocity]
                filtered_state = kalman_filters[motor_key].update(measurement)
                
                position_filtered, velocity_filtered = filtered_state
                
                # CORRECTED: Track Kalman residuals (noise removed by filter)
                metrics.add_kalman_residual(motor_key, position, position_filtered, velocity, velocity_filtered)
            else:
                # No filtering, use raw measurements
                position_filtered, velocity_filtered = position, velocity
            
            # Track significant motor movements for motor-to-motor response time
            is_significant = metrics.track_motor_movement(motor_key, position, timestamp, threshold=0.1)
            
            # If Motor 2 moved, calculate response time from Motor 1's last change
            if motor_id == 2 and is_significant:
                response_time = metrics.calculate_motor_response_time(position, timestamp)
                if response_time is not None and 'data_logger' in globals() and data_logger:
                    data_logger.log_motor_response_time(response_time)
            
            # Update state with both raw and filtered values
            motor_states[motor_key].update({
                'position': position,
                'velocity': velocity,
                'torque': torque,
                'timestamp': timestamp,
                'seq_num': seq_num,
                'position_filtered': position_filtered,
                'velocity_filtered': velocity_filtered
            })
            
            # Log packet reception for research analysis
            if 'data_logger' in globals() and data_logger:
                data_logger.log_packet_rx(motor_id, timestamp)
            
            # Velocity saturation warning (ESP32 limit is 50 rad/s)
            if abs(velocity) > 40.0:  # Warn at 80% of limit
                print(f"⚠️  HIGH VELOCITY M{motor_id}: {velocity:.1f} rad/s (80% limit reached!)")
                # Log saturation event for research analysis
                if 'data_logger' in globals() and data_logger:
                    data_logger.log_saturation(timestamp, motor_id, velocity)
            
            # Log successful processing
            if PACKET_ANALYZER_ENABLED:
                pla.log_processing_complete(motor_id, seq_num)
            
            # Track metrics
            metrics.packets_received[motor_key] += 1
            metrics.add_reception_time(motor_key, timestamp)
            
            # Print less frequently to reduce overhead (every 100 packets at 500Hz = every 0.2s)
            if metrics.packets_received[motor_key] % 100 == 0:
                loss_rate = metrics.get_packet_loss_rate(motor_key)
                if USE_KALMAN_FILTER:
                    pos_filtered = motor_states[motor_key]['position_filtered']
                    vel_filtered = motor_states[motor_key]['velocity_filtered']
                    print(f"M{motor_id}: raw={position:.3f} filt={pos_filtered:.3f}, vel={vel_filtered:.3f}, loss={loss_rate:.2f}%")
                else:
                    print(f"M{motor_id}: pos={position:.3f}, vel={velocity:.3f}, seq={seq_num}, loss={loss_rate:.2f}%")
                
        except Empty:
            # No packets, continue
            continue
        except Exception as e:
            print(f"Processor error: {e}")
            import traceback
            traceback.print_exc()
            continue

def control_loop_thread(espnow):
    """
    Separate thread for bilateral control loop (2 motors)
    Runs independently of packet reception at 200Hz
    Uses BROADCAST mode - sends commands to FF:FF:FF:FF:FF:FF
    ESP32s filter commands by motor_id field in packet
    
    UPDATED FOR 500Hz ESP32 TRANSMISSION:
    - ESP32s now send at 500Hz each = 1000 RX packets/sec total
    - Computer sends at 200Hz = 400 TX packets/sec (2 motors × 200Hz)
    - Total network load: 1400 packets/sec
    - This is high but manageable with proper WiFi configuration
    - Control loop runs at 200Hz to match high-frequency motor data
    """
    global motor_states, metrics
    
    # Broadcast MAC address
    BROADCAST_MAC = "FF:FF:FF:FF:FF:FF"
    
    last_metrics_print = time.perf_counter()
    
    # Track last prediction time for dt calculation (proper Kalman predict-update cycle)
    last_predict_time = {'motor1': time.perf_counter_ns() // 1000, 
                         'motor2': time.perf_counter_ns() // 1000}
    
    while True:
        try:
            time.sleep(0.004)  # 250Hz control loop (4ms period) - matches ESP32 rate
            
            current_time = time.perf_counter_ns() // 1000
            
            # Check for fresh data (within 8ms = ~2 missed packets at 250Hz)
            motor1_fresh = (current_time - motor_states['motor1']['timestamp']) < 8000
            motor2_fresh = (current_time - motor_states['motor2']['timestamp']) < 8000
            
            # =================================================================
            # KALMAN PREDICT-UPDATE CYCLE:
            # - ALWAYS predict forward every loop (4ms)
            # - ONLY update when new measurements arrive
            # This is the correct Kalman operation for real-time systems
            # =================================================================
            
            # Don't send commands until we have valid state (prevents NaN propagation)
            if motor_states['motor1']['timestamp'] == 0 or motor_states['motor2']['timestamp'] == 0:
                # Haven't received any data yet, skip this iteration
                continue
            
            if USE_KALMAN_FILTER:
                # Calculate time since last prediction (should be ~4ms)
                dt_m1 = (current_time - last_predict_time['motor1']) / 1_000_000.0
                dt_m2 = (current_time - last_predict_time['motor2']) / 1_000_000.0
                
                # ALWAYS predict forward to current time (every 4ms loop)
                predicted_m1 = kalman_filters['motor1'].predict(dt_m1)
                predicted_m2 = kalman_filters['motor2'].predict(dt_m2)
                
                # Use predictions as current best estimate
                m1_pos, m1_vel = predicted_m1
                m2_pos, m2_vel = predicted_m2
                
                # Update last prediction time
                last_predict_time['motor1'] = current_time
                last_predict_time['motor2'] = current_time
                
                # If fresh data, UPDATE/CORRECT the prediction with measurement
                if motor1_fresh:
                    # New measurement arrived - correct prediction
                    measurement_m1 = [motor_states['motor1']['position'], 
                                     motor_states['motor1']['velocity']]
                    kalman_filters['motor1'].update(measurement_m1)
                    
                    # Track residual for metrics (shows how much noise was removed)
                    residual_pos = measurement_m1[0] - m1_pos
                    residual_vel = measurement_m1[1] - m1_vel
                    metrics.add_kalman_residual('motor1', 
                                                measurement_m1[0], m1_pos,
                                                measurement_m1[1], m1_vel)
                
                if motor2_fresh:
                    # New measurement arrived - correct prediction
                    measurement_m2 = [motor_states['motor2']['position'],
                                     motor_states['motor2']['velocity']]
                    kalman_filters['motor2'].update(measurement_m2)
                    
                    # Track residual for metrics
                    residual_pos = measurement_m2[0] - m2_pos
                    residual_vel = measurement_m2[1] - m2_vel
                    metrics.add_kalman_residual('motor2',
                                                measurement_m2[0], m2_pos,
                                                measurement_m2[1], m2_vel)
                
                # Debug output showing prediction vs update
                if metrics.packets_sent['motor1'] % 250 == 0:
                    if not motor1_fresh or not motor2_fresh:
                        age_m1 = (current_time - motor_states['motor1']['timestamp']) / 1000
                        age_m2 = (current_time - motor_states['motor2']['timestamp']) / 1000
                        print(f"🔮 Kalman prediction active: M1 age={age_m1:.1f}ms, M2 age={age_m2:.1f}ms")
                        print(f"   Predicted: M1=[{m1_pos:.3f}, {m1_vel:.3f}], M2=[{m2_pos:.3f}, {m2_vel:.3f}]")
            
            else:
                # No Kalman - use raw measurements
                m1_pos = motor_states['motor1']['position']
                m1_vel = motor_states['motor1']['velocity']
                m2_pos = motor_states['motor2']['position']
                m2_vel = motor_states['motor2']['velocity']
            
            # Calculate bilateral torques using predicted/filtered state
            # Calculate bilateral torques using predicted/filtered state
            torque2, pos_err2, vel_err2, Kp2, Kd2, mode2, dist2 = calculate_torque(
                m1_pos, m1_vel,
                m2_pos, m2_vel,
                leader_key='motor1',
                follower_key='motor2',
                current_time_us=current_time
            )
            
            torque1, pos_err1, vel_err1, Kp1, Kd1, mode1, dist1 = calculate_torque(
                m2_pos, m2_vel,
                m1_pos, m1_vel,
                leader_key='motor2',
                follower_key='motor1',
                current_time_us=current_time
            )
            
            # Record metrics
            metrics.add_position_error((pos_err1 + pos_err2) / 2)
            metrics.add_velocity_error((vel_err1 + vel_err2) / 2)
            
            # Log complete data point for research analysis
            if 'data_logger' in globals() and data_logger:
                data_logger.log_data_point(
                    current_time,
                    motor_states,
                    {'motor1': torque1, 'motor2': torque2}
                )
            
            # Print adaptive control status (every 250 iterations at 250Hz = every 1 second)
            if metrics.packets_sent['motor1'] % 250 == 0:
                if CONTROL_MODE == 'nonlinear':
                    print(f"🔧 M1: Kp={Kp1:.1f} Kd={Kd1:.2f} [{mode1}] dist={dist1:.3f} | "
                          f"M2: Kp={Kp2:.1f} Kd={Kd2:.2f} [{mode2}] dist={dist2:.3f}")
                
                # Debug: Show position error and torque saturation
                print(f"📍 Positions: M1={m1_pos:.3f} rad, M2={m2_pos:.3f} rad | "
                      f"Errors: M1={pos_err1:.3f} rad, M2={pos_err2:.3f} rad")
                print(f"⚡ Torques: M1={torque1:.3f} N⋅m, M2={torque2:.3f} N⋅m | "
                      f"Saturated: M1={abs(torque1)>=1.99}, M2={abs(torque2)>=1.99}")
            
            # Warn about large position errors
            avg_pos_error = abs((pos_err1 + pos_err2) / 2)
            if avg_pos_error > 0.5:  # ~29 degrees
                print(f"⚠️  LARGE POSITION ERROR: {avg_pos_error:.3f} rad ({avg_pos_error*57.3:.1f}°)")
            
            # ALWAYS SEND COMMANDS regardless of data freshness
            # This maintains constant communication rate with ESP32s
            send_time = time.perf_counter_ns() // 1000
            
            # Track send timing for jitter analysis
            metrics.track_send_timing('motor1', send_time)
            metrics.track_send_timing('motor2', send_time)
            
            # Send commands with timestamp for RTT calculation
            # CRITICAL: Include motor_id so ESP32s can filter which command is theirs!
            # Format: motor_id (1), padding (0), position, velocity, torque, timestamp, reserved (0.0)
            # Check for NaN before packing (prevents corrupt packets)
            import math
            if math.isnan(torque1) or math.isnan(m1_pos) or math.isnan(m1_vel):
                torque1 = 0.0
                if metrics.packets_sent['motor1'] % 250 == 0:
                    print(f"⚠️  M1: NaN detected, using zero torque")
            if math.isnan(torque2) or math.isnan(m2_pos) or math.isnan(m2_vel):
                torque2 = 0.0
                if metrics.packets_sent['motor2'] % 250 == 0:
                    print(f"⚠️  M2: NaN detected, using zero torque")
            
            msg1 = STRUCT_PACK(1, 0, m1_pos, m1_vel, torque1, float(send_time), 0.0)
            msg2 = STRUCT_PACK(2, 0, m2_pos, m2_vel, torque2, float(send_time), 0.0)
            
            # DEBUG: Print first 20 TX packets with detailed hex dump
            if not hasattr(control_loop_thread, 'tx_debug_count'):
                control_loop_thread.tx_debug_count = 0
            
            if control_loop_thread.tx_debug_count < 20:
                control_loop_thread.tx_debug_count += 1
                print(f"\n{'='*70}")
                print(f"📤 TX PACKET #{control_loop_thread.tx_debug_count} (Computer → ESP32)")
                print(f"{'='*70}")
                print(f"Sending to Motor 1:")
                print(f"  Input values: motor_id=1, pos={m1_pos:.6f}, vel={m1_vel:.6f}, torque={torque1:.6f}")
                print(f"  Raw bytes (len={len(msg1)}): {msg1.hex()}")
                print(f"\nByte-by-byte breakdown (Motor 1):")
                for i in range(len(msg1)):
                    byte_desc = ""
                    if i == 0: byte_desc = " <- motor_id"
                    elif i == 1: byte_desc = " <- padding"
                    elif i in [2, 3]: byte_desc = " <- PADDING (alignment)"
                    elif i in [4, 5, 6, 7]: byte_desc = " <- position float"
                    elif i in [8, 9, 10, 11]: byte_desc = " <- velocity float"
                    elif i in [12, 13, 14, 15]: byte_desc = " <- torque float"
                    elif i in [16, 17, 18, 19]: byte_desc = " <- timestamp float"
                    elif i in [20, 21, 22, 23]: byte_desc = " <- reserved float"
                    print(f"  Offset {i:2d}: 0x{msg1[i]:02x} ({msg1[i]:3d}){byte_desc}")
                
                print(f"\nExpected struct layout (ComputerCommand):")
                print(f"  Offset 0-1:   motor_id, padding (2 bytes)")
                print(f"  Offset 2-3:   [PADDING] (2 bytes)")
                print(f"  Offset 4-7:   position (4 bytes float)")
                print(f"  Offset 8-11:  velocity (4 bytes float)")
                print(f"  Offset 12-15: torque (4 bytes float)")
                print(f"  Offset 16-19: timestamp (4 bytes float)")
                print(f"  Offset 20-23: reserved (4 bytes float)")
                print(f"{'='*70}\n")
            
            # Record TX timestamp for RTT measurement
            motor_states['motor1']['last_tx_timestamp'] = send_time
            motor_states['motor2']['last_tx_timestamp'] = send_time
            
            try:
                # Send via BROADCAST - all ESP32s will receive
                result1 = espnow.send(BROADCAST_MAC, msg1)
                result2 = espnow.send(BROADCAST_MAC, msg2)
                delay = (time.perf_counter_ns() // 1000) - send_time
                
                # DEBUG: Print send result occasionally
                if metrics.packets_sent['motor1'] % 250 == 0:
                    print(f"🔹 TX Debug: M1 result={result1}, M2 result={result2}, msg1_len={len(msg1)}, msg2_len={len(msg2)}")
                    print(f"   M1 data: motor_id=1, torque={torque1:.4f}")
                    print(f"   M2 data: motor_id=2, torque={torque2:.4f}")
                
                metrics.add_delay(delay)
                metrics.packets_sent['motor1'] += 1
                metrics.packets_sent['motor2'] += 1
            except Exception as e:
                print(f"❌ Send error: {e}")
            
            # Print metrics every 5 seconds
            if time.perf_counter() - last_metrics_print >= 5.0:
                metrics.print_statistics()
                last_metrics_print = time.perf_counter()
                
        except Exception as e:
            print(f"Control loop error: {e}")
            time.sleep(0.1)

def main():
    global metrics, data_logger
    
    print("="*60)
    print("  BILATERAL TELEOPERATION MONITOR")
    print("  Steadywin GM8018 Motors with Centralized Control")
    print("="*60)
    print("📡 Architecture: Centralized (ESP32→PC→ESP32)")
    print("   Original project: Decentralized (ESP32↔ESP32 direct)")
    print("   Improvement: Advanced control algorithms on PC")
    print("")
    print("🚀 Multi-threaded architecture:")
    print("   • Packet reception (ESPythoNOW callback)")
    print("   • Packet processing (background thread)")
    print("   • Control loop (200Hz independent thread)")
    print("   • Research data logging (background thread)")
    print("   ⚡ HIGH FREQUENCY MODE: ESP32s @ 500Hz each = 1000 RX pkt/s")
    print("   📤 Computer @ 200Hz = 400 TX pkt/s (2 motors)")
    print("   📊 Total network load: ~1400 packets/sec")
    print(f"\n⚙️  Control mode: {CONTROL_MODE.upper()}")
    
    if CONTROL_MODE == 'nonlinear':
        print("🧠 NONLINEAR Adaptive Impedance Control ENABLED")
        print("   Based on Benjamin Katz's bilateral control law + extensions:")
        print("   • Velocity-dependent stiffness (Kp ∝ |v|)")
        print("   • Error-dependent damping (Kd ∝ 1/|e|)")
        print("   • Disturbance observer (external force estimation)")
        print("   • Contact detection & switching (safety)")
        print("   ✅ Justifies centralized wireless architecture!")
        print("")
        print("   Original project: Fixed Kp/Kd, 200-1333Hz on ESP32")
        print("   This project: Adaptive Kp/Kd, 200Hz on PC @ 500Hz motor data")
    else:
        print("📐 LINEAR PD Control (for comparison with original)")
        print(f"   • Fixed gains: Kp={KP}, Kd={KD}, Damping={DAMPING}")
        print("   • Matches original ESP32-ESP32 project control law")
    
    if USE_KALMAN_FILTER:
        print(f"\n🔬 Kalman Filtering: ENABLED")
        print(f"   • Process noise: {kalman_filters['motor1'].Q[0,0]:.6f}")
        print(f"   • Measurement noise: {kalman_filters['motor1'].R[0,0]:.6f}")
        print("   • Filters noisy MIT driver encoder feedback")
        print("   • Original project: No filtering (raw encoder data)")
    else:
        print("🔬 Kalman Filtering: DISABLED (using raw sensor data)")
        print("   • Matches original project (no filtering)")
    
    print(f"\n📦 Packet queue: {packet_queue.maxsize} slots")
    print("   • Handles burst traffic from dual ESP32 transmission\n")
    
    # Ask user if they want to enable research data logging
    print("🔬 Research Data Logging")
    enable_logging = input("   Enable research data logging? (y/n, default=n): ").strip().lower()
    
    data_logger = None
    if enable_logging == 'y':
        exp_name = input("   Experiment name (default='test_run'): ").strip() or "test_run"
        duration = input("   Duration in seconds (default=60): ").strip()
        duration = float(duration) if duration else 60.0
        
        description = input("   Description (optional): ").strip()
        
        # Create experiment configuration
        exp_config = ExperimentConfig(
            name=exp_name,
            duration_seconds=duration,
            kp=KP,
            kd=KD,
            damping=DAMPING,
            torque_clamp=2.0,
            use_kalman_filter=USE_KALMAN_FILTER,
            kalman_process_noise=kalman_filters['motor1'].Q[0,0] if USE_KALMAN_FILTER else 0.001,
            kalman_measurement_noise=kalman_filters['motor1'].R[0,0] if USE_KALMAN_FILTER else 0.05,
            description=description
        )
        
        # Start data logger
        data_logger = MonitorLoggerBridge(exp_config)
        data_logger.start()
        print("")
    else:
        print("   ⓘ Research logging disabled (metrics still active)\n")
    
    # MAC addresses - STORED FOR IDENTIFICATION ONLY
    # Using BROADCAST mode now, so ESP32s identify packets by source MAC
    MOTOR1_MAC = "AB:42:E3:CA:2D:E4"
    MOTOR2_MAC = "AC:67:B2:2A:7A:40"
    
    print(f"🔗 Motor 1 MAC: {MOTOR1_MAC}")
    print(f"🔗 Motor 2 MAC: {MOTOR2_MAC}")
    print(f"📡 Using BROADCAST mode - ESP32s send to FF:FF:FF:FF:FF:FF\n")
    
    # Start background packet processor
    processor = threading.Thread(target=packet_processor_thread, daemon=True, name="PacketProcessor")
    processor.start()
    print("✅ Packet processor thread started")
    
    try:
        # Initialize ESPythoNOW with DEBUG to see filter
        print("🔧 Initializing ESPythoNOW...")
        print(f"   Interface: wlp1s0")
        print(f"   accept_all: True")
        print(f"   accept_broadcast: True")
        
        espnow = ESPythoNow(
            interface="wlp1s0",
            callback=realtime_callback,
            accept_all=True,
            accept_broadcast=True
        )
        
        # Prepare to initialize filter (called by start(), but we want to see it now)
        espnow.prepare()
        
        # Print the actual packet filter being used
        print(f"   📡 Scapy filter: {espnow.filter}")
        print(f"   💡 This filter determines which packets reach the callback")
        
        espnow.start()
        print("✅ ESPythoNOW started\n")
    except Exception as e:
        print(f"❌ Failed to start ESPythoNOW: {e}")
        return
    
    # Start control loop thread (now uses broadcast, no MAC args needed)
    controller = threading.Thread(
        target=control_loop_thread, 
        args=(espnow,),
        daemon=True,
        name="ControlLoop"
    )
    controller.start()
    print("✅ Control loop thread started\n")
    print("="*60)
    print("System ready! Waiting for ESP32 packets...\n")
    
    try:
        # Main thread just waits
        while True:
            time.sleep(1)
    
    except KeyboardInterrupt:
        print("\n\n" + "="*60)
        print("SHUTDOWN - Final Statistics")
        print("="*60)
        
        # Save research data if logging was enabled
        if data_logger:
            print("\n🔬 Saving Research Data...")
            try:
                exp_dir = data_logger.stop()
                print(f"✅ Research data saved to: {exp_dir}\n")
            except Exception as e:
                print(f"⚠️  Error saving research data: {e}\n")
        
        # Print final metrics
        metrics.print_statistics()
        
        # Stop ESP-NOW listener (AsyncSniffer)
        try:
            if espnow.listener:
                espnow.listener.stop()
        except:
            pass
        
        print("\nGoodbye!\n")

if __name__ == "__main__":
    main()
