#!/bin/bash
################################################################################
# Build Script for Extended Kalman Filter Implementation
# 
# This script compiles the bilateral teleoperation system with EKF support.
# Run on Linux with GCC installed.
################################################################################

set -e  # Exit on error

echo "═══════════════════════════════════════════════════════"
echo "  Building Extended Kalman Filter Implementation"
echo "═══════════════════════════════════════════════════════"
echo ""

cd "$(dirname "$0")/computer_monitor/c_implementation"

# Clean previous builds
echo "🧹 Cleaning previous builds..."
rm -f bilateral_teleop_full_c espnow_receiver linuxespnow_receive_enhanced unilateral_teleop_adaptive
echo "✅ Clean complete"
echo ""

# Build EKF library test
echo "🔨 Compiling EKF library..."
gcc -c ekf_2dof_arm.c -O3 -Wall -Wextra -std=c11 -lm
echo "✅ EKF library compiled"
echo ""

# Build unilateral adaptive controller with EKF
echo "🔨 Building unilateral_teleop_adaptive with EKF..."
gcc -O3 -Wall -Wextra -std=c11 -o unilateral_teleop_adaptive \
    unilateral_teleop_adaptive.c ekf_2dof_arm.c -lm -lpthread
echo "✅ Built: unilateral_teleop_adaptive"
echo ""

# Build other targets
echo "🔨 Building other targets..."
gcc -O3 -Wall -Wextra -std=c11 -o bilateral_teleop_full_c bilateral_teleop_full_c.c -lm -lpthread
gcc -O3 -Wall -Wextra -std=c11 -o espnow_receiver espnow_receiver.c -lm -lpthread
gcc -O3 -Wall -Wextra -std=c11 -o linuxespnow_receive_enhanced linuxespnow_receive_enhanced.c -lm -lpthread
echo "✅ All targets built"
echo ""

echo "═══════════════════════════════════════════════════════"
echo "  Build Complete!"
echo "═══════════════════════════════════════════════════════"
echo ""
echo "📦 Built binaries:"
echo "   - unilateral_teleop_adaptive (with EKF)"
echo "   - bilateral_teleop_full_c"
echo "   - espnow_receiver"
echo "   - linuxespnow_receive_enhanced"
echo ""
echo "🚀 Usage:"
echo "   sudo ./unilateral_teleop_adaptive wlp1s0"
echo ""
echo "📊 EKF Features:"
echo "   - 6-state model: [θ1, ω1, θ2, ω2, x_ee, y_ee]"
echo "   - Nonlinear forward kinematics"
echo "   - Computational cost: ~3-5ms (vs 0.5ms linear KF)"
echo "   - Justifies PC-based centralized architecture"
echo ""
