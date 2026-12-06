/****************************************************************************************
 * Extended Kalman Filter for 2-DOF Planar Arm
 * 
 * State Vector (6D): x = [θ1, ω1, θ2, ω2, x_ee, y_ee]
 *   - θ1, θ2: Joint angles (rad)
 *   - ω1, ω2: Joint angular velocities (rad/s)
 *   - x_ee, y_ee: End-effector Cartesian position (m)
 * 
 * Nonlinear Model: Forward kinematics
 *   x_ee = L1*cos(θ1) + L2*cos(θ1+θ2)
 *   y_ee = L1*sin(θ1) + L2*sin(θ1+θ2)
 * 
 * Measurement: z = [θ1, θ2] (encoder measurements)
 * 
 * Computational Cost: ~3-5ms due to trigonometric Jacobian computation
 * (vs. 0.5ms for linear KF) - This justifies centralized PC processing!
 * 
 * Reference: ROS robot_localization package uses similar EKF approach
 ****************************************************************************************/

#ifndef EKF_2DOF_ARM_H
#define EKF_2DOF_ARM_H

#include <math.h>
#include <string.h>

#define EKF_STATE_DIM 6
#define EKF_MEAS_DIM 2

typedef struct {
    double x[EKF_STATE_DIM];           // State: [θ1, ω1, θ2, ω2, x_ee, y_ee]
    double P[EKF_STATE_DIM][EKF_STATE_DIM];  // Covariance
    double Q[EKF_STATE_DIM][EKF_STATE_DIM];  // Process noise
    double R[EKF_MEAS_DIM][EKF_MEAS_DIM];    // Measurement noise
    
    double L1;  // Link 1 length (m)
    double L2;  // Link 2 length (m)
    
    int initialized;
    double last_dt;
} EKF_2DOF;

// Initialize EKF with arm parameters
void ekf_init(EKF_2DOF *ekf, double L1, double L2, double process_noise, double meas_noise);

// Prediction step (propagate state using nonlinear dynamics)
void ekf_predict(EKF_2DOF *ekf, double dt);

// Update step (correct state using encoder measurements)
void ekf_update(EKF_2DOF *ekf, double theta1_meas, double theta2_meas);

// Utility functions
double wrap_angle(double angle);
double angle_diff(double a, double b);

#endif // EKF_2DOF_ARM_H
