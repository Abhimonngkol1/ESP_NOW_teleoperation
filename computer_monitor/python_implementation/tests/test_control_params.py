#!/usr/bin/env python3
"""
Quick test to verify control parameter tuning
Simulates the control loop response without requiring ESP32s
"""

import math

# Control parameters - BALANCED configuration
KP = 10.0
KD = 1.0
DAMPING = 0.3
TORQUE_CLAMP = 2.0

# ESP32 motor model
INERTIA = 0.01      # kg⋅m²
MOTOR_DAMPING = 0.05  # N⋅m⋅s/rad
MAX_VELOCITY = 50.0   # rad/s


def calculate_torque(leader_pos, leader_vel, follower_pos, follower_vel):
    """Control law from monitor_with_metrics.py"""
    pos_error = follower_pos - leader_pos
    vel_error = follower_vel - leader_vel
    torque = (KP * pos_error) + (KD * vel_error) - (DAMPING * leader_vel)
    torque = max(-TORQUE_CLAMP, min(TORQUE_CLAMP, torque))
    return torque, pos_error, vel_error

def simulate_motor_dynamics(position, velocity, applied_torque, dt):
    """Simulate ESP32 motor dynamics"""
    # Brushless motor: a = (T - damping*v) / I
    acceleration = (applied_torque - MOTOR_DAMPING * velocity) / INERTIA
    
    # Integrate
    new_velocity = velocity + acceleration * dt
    new_velocity = max(-MAX_VELOCITY, min(MAX_VELOCITY, new_velocity))
    
    new_position = position + new_velocity * dt
    
    # Wrap position to [-π, π]
    while new_position > math.pi:
        new_position -= 2.0 * math.pi
    while new_position < -math.pi:
        new_position += 2.0 * math.pi
    
    return new_position, new_velocity


def run_step_response_test(initial_error=0.2):
    """Simulate step response to position error"""
    print(f"\n{'='*70}")
    print(f"STEP RESPONSE TEST: Initial position error = {initial_error:.3f} rad ({initial_error*57.3:.1f}°)")
    print(f"Control gains: Kp={KP}, Kd={KD}, Damping={DAMPING}, Torque_Clamp={TORQUE_CLAMP}")
    print(f"{'='*70}\n")
    print(f"{'Time':>6} {'Pos1':>8} {'Vel1':>8} {'Pos2':>8} {'Vel2':>8} {'Error':>8} {'Torque':>8} {'Saturated':>10}")
    print("-" * 70)
    
    # Initialize: motor1 at 0, motor2 offset by initial_error
    pos1, vel1 = 0.0, 0.0
    pos2, vel2 = initial_error, 0.0
    
    dt = 0.01  # 100Hz control loop
    max_velocity_seen = 0.0
    
    for i in range(200):  # 2 seconds
        t = i * dt
        
        # Calculate bilateral torques (motor2 follows motor1)
        torque2, pos_err, vel_err = calculate_torque(pos1, vel1, pos2, vel2)
        torque1 = 0.0  # Motor 1 is held fixed
        
        # Apply torques and simulate dynamics
        pos1, vel1 = simulate_motor_dynamics(pos1, vel1, torque1, dt)
        pos2, vel2 = simulate_motor_dynamics(pos2, vel2, torque2, dt)
        
        max_velocity_seen = max(max_velocity_seen, abs(vel1), abs(vel2))
        
        # Print every 0.1s
        if i % 10 == 0:
            saturated = "YES" if abs(vel2) > 40.0 else "no"
            print(f"{t:6.2f} {pos1:8.3f} {vel1:8.3f} {pos2:8.3f} {vel2:8.3f} {pos_err:8.3f} {torque2:8.3f} {saturated:>10}")
    
    print("-" * 70)
    print(f"Peak velocity: {max_velocity_seen:.2f} rad/s ({max_velocity_seen/MAX_VELOCITY*100:.1f}% of limit)")
    
    if max_velocity_seen < 40.0:
        print("✓ NO SATURATION - Good!")
    elif max_velocity_seen < 50.0:
        print("⚠️  Approaching saturation, reduce gains")
    else:
        print("❌ SATURATION - Reduce gains!")
    
    return max_velocity_seen

if __name__ == "__main__":
    print("\n" + "="*70)
    print("BILATERAL TELEOP CONTROL PARAMETER VALIDATION")
    print("="*70)
    
    # Test different initial position errors
    errors = [0.1, 0.2, 0.5, 1.0]  # rad
    
    for error in errors:
        peak_vel = run_step_response_test(error)
        if peak_vel >= 50.0:
            print(f"\n❌ FAILED at {error:.1f} rad error - reduce gains!\n")
            break
    else:
        print(f"\n{'='*70}")
        print("✓ ALL TESTS PASSED - Control parameters are safe!")
        print(f"{'='*70}\n")

