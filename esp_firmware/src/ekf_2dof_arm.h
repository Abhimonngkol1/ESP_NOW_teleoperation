/****************************************************************************************
 * Extended Kalman Filter for 2-DOF Planar Arm (ESP32 Optimized)
 * 
 * State Vector (6D): x = [θ1, ω1, θ2, ω2, x_ee, y_ee]
 * Measurement: z = [θ1, θ2] (encoder measurements)
 * 
 * Computational Cost: ~3-5ms on ESP32 (240 MHz)
 * This will demonstrate ESP32 performance degradation compared to PC!
 ****************************************************************************************/

#ifndef EKF_2DOF_ARM_H
#define EKF_2DOF_ARM_H

#include <Arduino.h>
#include <math.h>

#define EKF_STATE_DIM 6
#define EKF_MEAS_DIM 2

typedef struct {
    float x[EKF_STATE_DIM];           // State: [θ1, ω1, θ2, ω2, x_ee, y_ee]
    float P[EKF_STATE_DIM][EKF_STATE_DIM];  // Covariance
    float Q[EKF_STATE_DIM][EKF_STATE_DIM];  // Process noise
    float R[EKF_MEAS_DIM][EKF_MEAS_DIM];    // Measurement noise
    
    float L1;  // Link 1 length (m)
    float L2;  // Link 2 length (m)
    
    bool initialized;
    float last_dt;
} EKF_2DOF;

// Initialize EKF with arm parameters
void ekf_init(EKF_2DOF *ekf, float L1, float L2, float process_noise, float meas_noise);

// Prediction step (propagate state using nonlinear dynamics)
void ekf_predict(EKF_2DOF *ekf, float dt);

// Update step (correct state using encoder measurements)
void ekf_update(EKF_2DOF *ekf, float theta1_meas, float theta2_meas);

// Utility functions
float wrap_angle_ekf(float angle);
float angle_diff_ekf(float a, float b);

#endif // EKF_2DOF_ARM_H
