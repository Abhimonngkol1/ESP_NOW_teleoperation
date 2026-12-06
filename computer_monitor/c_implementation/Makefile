# Makefile for Bilateral Teleoperation C Implementation with EKF

CC = gcc
CFLAGS = -O3 -Wall -Wextra -std=c11
LIBS = -lm -lpthread

# Targets
FULL_C_TARGET = bilateral_teleop_full_c
RECEIVER_TARGET = espnow_receiver
ENHANCED_RECEIVER = linuxespnow_receive_enhanced
ADAPTIVE_TARGET = unilateral_teleop_adaptive

# Source files
FULL_C_SRC = bilateral_teleop_full_c.c
RECEIVER_SRC = espnow_receiver.c
ENHANCED_RECEIVER_SRC = linuxespnow_receive_enhanced.c
ADAPTIVE_SRC = unilateral_teleop_adaptive.c ekf_2dof_arm.c

# Default target
all: $(FULL_C_TARGET) $(RECEIVER_TARGET) $(ENHANCED_RECEIVER) $(ADAPTIVE_TARGET)

# Full C implementation (recommended)
$(FULL_C_TARGET): $(FULL_C_SRC)
	$(CC) $(CFLAGS) -o $(FULL_C_TARGET) $(FULL_C_SRC) $(LIBS)
	@echo "✅ Built: $(FULL_C_TARGET)"
	@echo "   Run: sudo ./$(FULL_C_TARGET) wlp1s0"

# Simple receiver (for testing)
$(RECEIVER_TARGET): $(RECEIVER_SRC)
	$(CC) $(CFLAGS) -o $(RECEIVER_TARGET) $(RECEIVER_SRC) $(LIBS)
	@echo "✅ Built: $(RECEIVER_TARGET)"

# Enhanced baseline receiver (for diagnostics)
$(ENHANCED_RECEIVER): $(ENHANCED_RECEIVER_SRC)
	$(CC) $(CFLAGS) -o $(ENHANCED_RECEIVER) $(ENHANCED_RECEIVER_SRC) $(LIBS)
	@echo "✅ Built: $(ENHANCED_RECEIVER)"
	@echo "   Run: sudo ./$(ENHANCED_RECEIVER) wlp1s0"

# Adaptive controller with EKF (2-DOF arm model)
$(ADAPTIVE_TARGET): $(ADAPTIVE_SRC)
	$(CC) $(CFLAGS) -o $(ADAPTIVE_TARGET) unilateral_teleop_adaptive.c ekf_2dof_arm.c $(LIBS)
	@echo "✅ Built: $(ADAPTIVE_TARGET) with Extended Kalman Filter"
	@echo "   EKF: 6-state 2-DOF arm forward kinematics (~3-5ms compute)"
	@echo "   Run: sudo ./$(ADAPTIVE_TARGET) wlp1s0"

# Clean
clean:
	rm -f $(FULL_C_TARGET) $(RECEIVER_TARGET) $(ENHANCED_RECEIVER) $(ADAPTIVE_TARGET)
	@echo "✅ Cleaned build artifacts"

# Install dependencies (Ubuntu/Debian)
install-deps:
	@echo "Installing Python dependencies for analysis..."
	pip3 install pandas numpy matplotlib
	@echo "✅ Dependencies installed"

# Help
help:
	@echo "Bilateral Teleoperation Build System"
	@echo ""
	@echo "Targets:"
	@echo "  make all             - Build all programs (default)"
	@echo "  make $(FULL_C_TARGET)    - Build full C controller (RECOMMENDED)"
	@echo "  make $(RECEIVER_TARGET)  - Build simple receiver"
	@echo "  make clean           - Remove build artifacts"
	@echo "  make install-deps    - Install Python analysis dependencies"
	@echo ""
	@echo "Usage:"
	@echo "  sudo ./$(FULL_C_TARGET) wlp1s0"
	@echo "  python3 analyze_bilateral_logs.py bilateral_log_*.csv"

.PHONY: all clean install-deps help
