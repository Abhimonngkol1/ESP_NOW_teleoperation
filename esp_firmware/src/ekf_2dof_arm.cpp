
#include "ekf_2dof_arm.h"

// Helper: Wrap angle to [-π, π]
float wrap_angle_ekf(float angle) {
    while (angle > PI) angle -= 2.0f * PI;
    while (angle < -PI) angle += 2.0f * PI;
    return angle;
}

// Helper: Angle difference with wraparound
float angle_diff_ekf(float a, float b) {
    float diff = a - b;
    return wrap_angle_ekf(diff);
}

// Forward kinematics: Compute end-effector position from joint angles
static void forward_kinematics(float theta1, float theta2, float L1, float L2,
                               float *x_ee, float *y_ee) {
    *x_ee = L1 * cosf(theta1) + L2 * cosf(theta1 + theta2);
    *y_ee = L1 * sinf(theta1) + L2 * sinf(theta1 + theta2);
}

// Jacobian of forward kinematics: ∂(x_ee, y_ee)/∂(θ1, θ2)
// This is the EXPENSIVE operation on ESP32! Multiple sin/cos evaluations
static void forward_kinematics_jacobian(float theta1, float theta2, float L1, float L2,
                                       float J[2][2]) {
    float s1 = sinf(theta1);
    float c1 = cosf(theta1);
    float s12 = sinf(theta1 + theta2);
    float c12 = cosf(theta1 + theta2);
    
    // J = [∂x/∂θ1  ∂x/∂θ2]
    //     [∂y/∂θ1  ∂y/∂θ2]
    J[0][0] = -L1 * s1 - L2 * s12;  // ∂x/∂θ1
    J[0][1] = -L2 * s12;             // ∂x/∂θ2
    J[1][0] =  L1 * c1 + L2 * c12;  // ∂y/∂θ1
    J[1][1] =  L2 * c12;             // ∂y/∂θ2
}

// Initialize EKF
void ekf_init(EKF_2DOF *ekf, float L1, float L2, float process_noise, float meas_noise) {
    memset(ekf, 0, sizeof(EKF_2DOF));
    
    ekf->L1 = L1;
    ekf->L2 = L2;
    
    // Initial covariance (diagonal)
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        ekf->P[i][i] = 1.0f;
    }
    
    // Process noise Q (diagonal)
    ekf->Q[0][0] = process_noise;         // θ1
    ekf->Q[1][1] = process_noise * 2.0f;  // ω1
    ekf->Q[2][2] = process_noise;         // θ2
    ekf->Q[3][3] = process_noise * 2.0f;  // ω2
    ekf->Q[4][4] = process_noise * 0.5f;  // x_ee
    ekf->Q[5][5] = process_noise * 0.5f;  // y_ee
    
    // Measurement noise R (2x2)
    ekf->R[0][0] = meas_noise;
    ekf->R[1][1] = meas_noise;
    
    ekf->initialized = false;
    ekf->last_dt = 0.001f;
}

// EKF Prediction Step
void ekf_predict(EKF_2DOF *ekf, float dt) {
    if (!ekf->initialized || dt <= 0 || dt > 0.1f) return;
    
    ekf->last_dt = dt;
    
    // ============================================================
    // STEP 1: NONLINEAR STATE PROPAGATION
    // ============================================================
    float theta1_new = ekf->x[0] + ekf->x[1] * dt;
    float omega1_new = ekf->x[1];
    float theta2_new = ekf->x[2] + ekf->x[3] * dt;
    float omega2_new = ekf->x[3];
    
    // Nonlinear forward kinematics
    float x_ee_new, y_ee_new;
    forward_kinematics(theta1_new, theta2_new, ekf->L1, ekf->L2, &x_ee_new, &y_ee_new);
    
    // Wrap angles
    theta1_new = wrap_angle_ekf(theta1_new);
    theta2_new = wrap_angle_ekf(theta2_new);
    
    // Update state
    ekf->x[0] = theta1_new;
    ekf->x[1] = omega1_new;
    ekf->x[2] = theta2_new;
    ekf->x[3] = omega2_new;
    ekf->x[4] = x_ee_new;
    ekf->x[5] = y_ee_new;
    
    // ============================================================
    // STEP 2: COMPUTE JACOBIAN (EXPENSIVE ON ESP32!)
    // ============================================================
    float F[EKF_STATE_DIM][EKF_STATE_DIM] = {0};
    
    // Identity terms
    for (int i = 0; i < EKF_STATE_DIM; i++) F[i][i] = 1.0f;
    
    // Constant velocity model derivatives
    F[0][1] = dt;  // ∂θ1/∂ω1
    F[2][3] = dt;  // ∂θ2/∂ω2
    
    // Forward kinematics Jacobian
    float J_fk[2][2];
    forward_kinematics_jacobian(theta1_new, theta2_new, ekf->L1, ekf->L2, J_fk);
    
    // Chain rule
    F[4][0] = J_fk[0][0];  // ∂x_ee/∂θ1
    F[4][2] = J_fk[0][1];  // ∂x_ee/∂θ2
    F[5][0] = J_fk[1][0];  // ∂y_ee/∂θ1
    F[5][2] = J_fk[1][1];  // ∂y_ee/∂θ2
    
    // ============================================================
    // STEP 3: COVARIANCE PROPAGATION (6x6 MATRICES!)
    // ============================================================
    // P = F * P * F^T + Q
    
    // Temp = F * P
    float temp[EKF_STATE_DIM][EKF_STATE_DIM] = {0};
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
            ekf->P[i][j] = ekf->Q[i][j];
            for (int k = 0; k < EKF_STATE_DIM; k++) {
                ekf->P[i][j] += temp[i][k] * F[j][k];
            }
        }
    }
}

// EKF Update Step
void ekf_update(EKF_2DOF *ekf, float theta1_meas, float theta2_meas) {
    if (!ekf->initialized) {
        // Initialize with first measurement
        ekf->x[0] = theta1_meas;
        ekf->x[1] = 0.0f;
        ekf->x[2] = theta2_meas;
        ekf->x[3] = 0.0f;
        forward_kinematics(theta1_meas, theta2_meas, ekf->L1, ekf->L2, 
                          &ekf->x[4], &ekf->x[5]);
        ekf->initialized = true;
        return;
    }
    
    // ============================================================
    // STEP 1: INNOVATION
    // ============================================================
    float theta1_diff = angle_diff_ekf(theta1_meas, ekf->x[0]);
    float theta2_diff = angle_diff_ekf(theta2_meas, ekf->x[2]);
    
    float z[2] = {ekf->x[0] + theta1_diff, ekf->x[2] + theta2_diff};
    
    float y[2];
    y[0] = z[0] - ekf->x[0];
    y[1] = z[1] - ekf->x[2];
    
    // ============================================================
    // STEP 2: INNOVATION COVARIANCE
    // ============================================================
    // S = H * P * H^T + R
    float S[2][2];
    S[0][0] = ekf->P[0][0] + ekf->R[0][0];
    S[0][1] = ekf->P[0][2];
    S[1][0] = ekf->P[2][0];
    S[1][1] = ekf->P[2][2] + ekf->R[1][1];
    
    // Invert S
    float det = S[0][0] * S[1][1] - S[0][1] * S[1][0];
    if (fabsf(det) < 1e-10f) return;
    
    float S_inv[2][2];
    S_inv[0][0] =  S[1][1] / det;
    S_inv[0][1] = -S[0][1] / det;
    S_inv[1][0] = -S[1][0] / det;
    S_inv[1][1] =  S[0][0] / det;
    
    // ============================================================
    // STEP 3: KALMAN GAIN
    // ============================================================
    float K[EKF_STATE_DIM][2];
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        K[i][0] = ekf->P[i][0] * S_inv[0][0] + ekf->P[i][2] * S_inv[0][1];
        K[i][1] = ekf->P[i][0] * S_inv[1][0] + ekf->P[i][2] * S_inv[1][1];
    }
    
    // ============================================================
    // STEP 4: STATE UPDATE
    // ============================================================
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        ekf->x[i] += K[i][0] * y[0] + K[i][1] * y[1];
    }
    
    // Wrap angles
    ekf->x[0] = wrap_angle_ekf(ekf->x[0]);
    ekf->x[2] = wrap_angle_ekf(ekf->x[2]);
    
    // ============================================================
    // STEP 5: COVARIANCE UPDATE
    // ============================================================
    float KH[EKF_STATE_DIM][EKF_STATE_DIM] = {0};
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        KH[i][0] = K[i][0];
        KH[i][2] = K[i][1];
    }
    
    float temp_P[EKF_STATE_DIM][EKF_STATE_DIM];
    for (int i = 0; i < EKF_STATE_DIM; i++) {
        for (int j = 0; j < EKF_STATE_DIM; j++) {
            temp_P[i][j] = 0.0f;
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
