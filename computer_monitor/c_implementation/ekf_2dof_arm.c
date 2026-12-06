/****************************************************************************************
 * Extended Kalman Filter Implementation for 2-DOF Planar Arm
 * 
 * This is a COMPUTATIONALLY EXPENSIVE algorithm (~3-5ms per update)
 * due to trigonometric Jacobian calculations. This justifies our
 * centralized architecture: PC can handle this easily, ESP32 cannot!
 * 
 * Algorithm Steps:
 * 1. PREDICT: Propagate state using nonlinear dynamics + Jacobian linearization
 * 2. UPDATE: Correct state using encoder measurements
 * 
 * Key Features:
 * - Forward kinematics: Maps joint angles → end-effector position
 * - Jacobian computation: Required for covariance propagation (expensive!)
 * - Measurement: Only joint angles measured (end-effector inferred)
 ****************************************************************************************/

#include "ekf_2dof_arm.h"

// Helper: Wrap angle to [-π, π]
double wrap_angle(double angle) {
    while (angle > M_PI) angle -= 2.0 * M_PI;
    while (angle < -M_PI) angle += 2.0 * M_PI;
    return angle;
}

// Helper: Angle difference with wraparound
double angle_diff(double a, double b) {
    double diff = a - b;
    return wrap_angle(diff);
}

// Forward kinematics: Compute end-effector position from joint angles
static void forward_kinematics(double theta1, double theta2, double L1, double L2,
                               double *x_ee, double *y_ee) {
    *x_ee = L1 * cos(theta1) + L2 * cos(theta1 + theta2);
    *y_ee = L1 * sin(theta1) + L2 * sin(theta1 + theta2);
}

// Jacobian of forward kinematics: ∂(x_ee, y_ee)/∂(θ1, θ2)
// This is the EXPENSIVE operation! Multiple sin/cos evaluations
static void forward_kinematics_jacobian(double theta1, double theta2, double L1, double L2,
                                       double J[2][2]) {
    double s1 = sin(theta1);
    double c1 = cos(theta1);
    double s12 = sin(theta1 + theta2);
    double c12 = cos(theta1 + theta2);
    
    // J = [∂x/∂θ1  ∂x/∂θ2]
    //     [∂y/∂θ1  ∂y/∂θ2]
    J[0][0] = -L1 * s1 - L2 * s12;  // ∂x/∂θ1
    J[0][1] = -L2 * s12;             // ∂x/∂θ2
    J[1][0] =  L1 * c1 + L2 * c12;  // ∂y/∂θ1
    J[1][1] =  L2 * c12;             // ∂y/∂θ2
}

// Initialize EKF
void ekf_init(EKF_2DOF *ekf, double L1, double L2, double process_noise, double meas_noise) {
    memset(ekf, 0, sizeof(EKF_2DOF));
    
    ekf->L1 = L1;
    ekf->L2 = L2;
    
    // Initial covariance (diagonal)
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        ekf->P[i][i] = 1.0;
    }
    
    // Process noise Q (diagonal) - angles less certain than derived positions
    ekf->Q[0][0] = process_noise;         // θ1
    ekf->Q[1][1] = process_noise * 2.0;   // ω1 (velocities more uncertain)
    ekf->Q[2][2] = process_noise;         // θ2
    ekf->Q[3][3] = process_noise * 2.0;   // ω2
    ekf->Q[4][4] = process_noise * 0.5;   // x_ee (derived from angles)
    ekf->Q[5][5] = process_noise * 0.5;   // y_ee
    
    // Measurement noise R (2x2 - joint angles only)
    ekf->R[0][0] = meas_noise;
    ekf->R[1][1] = meas_noise;
    
    ekf->initialized = 0;
    ekf->last_dt = 0.001;  // 1ms default
}

// EKF Prediction Step
void ekf_predict(EKF_2DOF *ekf, double dt) {
    if (!ekf->initialized || dt <= 0 || dt > 0.1) return;
    
    ekf->last_dt = dt;
    
    // ============================================================
    // STEP 1: NONLINEAR STATE PROPAGATION
    // ============================================================
    // Constant velocity model: θ_new = θ + ω*dt
    double theta1_new = ekf->x[0] + ekf->x[1] * dt;
    double omega1_new = ekf->x[1];  // Constant velocity assumption
    double theta2_new = ekf->x[2] + ekf->x[3] * dt;
    double omega2_new = ekf->x[3];
    
    // Nonlinear forward kinematics for end-effector
    double x_ee_new, y_ee_new;
    forward_kinematics(theta1_new, theta2_new, ekf->L1, ekf->L2, &x_ee_new, &y_ee_new);
    
    // Wrap angles
    theta1_new = wrap_angle(theta1_new);
    theta2_new = wrap_angle(theta2_new);
    
    // Update state
    ekf->x[0] = theta1_new;
    ekf->x[1] = omega1_new;
    ekf->x[2] = theta2_new;
    ekf->x[3] = omega2_new;
    ekf->x[4] = x_ee_new;
    ekf->x[5] = y_ee_new;
    
    // ============================================================
    // STEP 2: COMPUTE JACOBIAN (EXPENSIVE!)
    // ============================================================
    // Linearize around current state: F = ∂f/∂x
    double F[EKF_STATE_DIM][EKF_STATE_DIM] = {0};
    
    // Identity terms
    for (int i = 0; i < EKF_STATE_DIM; i++) F[i][i] = 1.0;
    
    // Constant velocity model derivatives
    F[0][1] = dt;  // ∂θ1/∂ω1 = dt
    F[2][3] = dt;  // ∂θ2/∂ω2 = dt
    
    // Forward kinematics Jacobian: ∂(x_ee, y_ee)/∂(θ1, θ2)
    double J_fk[2][2];
    forward_kinematics_jacobian(theta1_new, theta2_new, ekf->L1, ekf->L2, J_fk);
    
    // Chain rule: end-effector depends on angles
    F[4][0] = J_fk[0][0];  // ∂x_ee/∂θ1
    F[4][2] = J_fk[0][1];  // ∂x_ee/∂θ2
    F[5][0] = J_fk[1][0];  // ∂y_ee/∂θ1
    F[5][2] = J_fk[1][1];  // ∂y_ee/∂θ2
    
    // ============================================================
    // STEP 3: COVARIANCE PROPAGATION
    // ============================================================
    // P = F * P * F^T + Q
    
    // Temp = F * P
    double temp[EKF_STATE_DIM][EKF_STATE_DIM] = {0};
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        for (int j = 0; j < EKF_STATE_DIM; j++) {
            for (int k = 0; k < EKF_STATE_DIM; k++) {
                temp[i][j] += F[i][k] * ekf->P[k][j];
            }
        }
    }
    
    // P = Temp * F^T + Q
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        for (int j = 0; j < EKF_STATE_DIM; j++) {
            ekf->P[i][j] = ekf->Q[i][j];  // Add process noise
            for (int k = 0; k < EKF_STATE_DIM; k++) {
                ekf->P[i][j] += temp[i][k] * F[j][k];  // F^T means F[j][k]
            }
        }
    }
}

// EKF Update Step
void ekf_update(EKF_2DOF *ekf, double theta1_meas, double theta2_meas) {
    if (!ekf->initialized) {
        // Initialize with first measurement
        ekf->x[0] = theta1_meas;
        ekf->x[1] = 0.0;  // Velocity unknown
        ekf->x[2] = theta2_meas;
        ekf->x[3] = 0.0;
        forward_kinematics(theta1_meas, theta2_meas, ekf->L1, ekf->L2, 
                          &ekf->x[4], &ekf->x[5]);
        ekf->initialized = 1;
        return;
    }
    
    // ============================================================
    // STEP 1: INNOVATION
    // ============================================================
    // Measurement model: z = [θ1, θ2] = H * x
    // H = [1 0 0 0 0 0]  (measure θ1)
    //     [0 0 1 0 0 0]  (measure θ2)
    
    // Handle angle wraparound
    double theta1_diff = angle_diff(theta1_meas, ekf->x[0]);
    double theta2_diff = angle_diff(theta2_meas, ekf->x[2]);
    
    double z[2] = {ekf->x[0] + theta1_diff, ekf->x[2] + theta2_diff};
    
    // Innovation: y = z - H*x
    double y[2];
    y[0] = z[0] - ekf->x[0];
    y[1] = z[1] - ekf->x[2];
    
    // ============================================================
    // STEP 2: INNOVATION COVARIANCE
    // ============================================================
    // S = H * P * H^T + R
    // For our H, this simplifies to S = P[0,0], P[2,2] + R
    
    double S[2][2];
    S[0][0] = ekf->P[0][0] + ekf->R[0][0];
    S[0][1] = ekf->P[0][2];
    S[1][0] = ekf->P[2][0];
    S[1][1] = ekf->P[2][2] + ekf->R[1][1];
    
    // Invert S (2x2)
    double det = S[0][0] * S[1][1] - S[0][1] * S[1][0];
    if (fabs(det) < 1e-10) return;  // Singular
    
    double S_inv[2][2];
    S_inv[0][0] =  S[1][1] / det;
    S_inv[0][1] = -S[0][1] / det;
    S_inv[1][0] = -S[1][0] / det;
    S_inv[1][1] =  S[0][0] / det;
    
    // ============================================================
    // STEP 3: KALMAN GAIN
    // ============================================================
    // K = P * H^T * S^-1
    // For our H, this is columns 0 and 2 of P, multiplied by S^-1
    
    double K[EKF_STATE_DIM][2];
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        K[i][0] = ekf->P[i][0] * S_inv[0][0] + ekf->P[i][2] * S_inv[0][1];
        K[i][1] = ekf->P[i][0] * S_inv[1][0] + ekf->P[i][2] * S_inv[1][1];
    }
    
    // ============================================================
    // STEP 4: STATE UPDATE
    // ============================================================
    // x = x + K * y
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        ekf->x[i] += K[i][0] * y[0] + K[i][1] * y[1];
    }
    
    // Wrap angles
    ekf->x[0] = wrap_angle(ekf->x[0]);
    ekf->x[2] = wrap_angle(ekf->x[2]);
    
    // ============================================================
    // STEP 5: COVARIANCE UPDATE
    // ============================================================
    // P = (I - K*H) * P
    
    // Temp = K * H
    double KH[EKF_STATE_DIM][EKF_STATE_DIM] = {0};
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        KH[i][0] = K[i][0];  // H has 1 at [0,0]
        KH[i][2] = K[i][1];  // H has 1 at [1,2]
    }
    
    // P = P - K*H*P
    double temp_P[EKF_STATE_DIM][EKF_STATE_DIM];
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        for (int j = 0; j < EKF_STATE_DIM; j++) {
            temp_P[i][j] = 0.0;
            for (int k = 0; k < EKF_STATE_DIM; k++) {
                temp_P[i][j] += KH[i][k] * ekf->P[k][j];
            }
        }
    }
    
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        for (int j = 0; j < EKF_STATE_DIM; j++) {
            ekf->P[i][j] -= temp_P[i][j];
        }
    }
}
