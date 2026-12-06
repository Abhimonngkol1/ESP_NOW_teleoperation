#!/bin/bash
#
# Quick Test Script for Adaptive Unilateral Control
# This script sets up WiFi monitor mode and runs the adaptive control program
#

set -e

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo -e "${GREEN}======================================${NC}"
echo -e "${GREEN}Adaptive Unilateral Control Quick Test${NC}"
echo -e "${GREEN}======================================${NC}"

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo -e "${RED}Please run as root (sudo)${NC}"
    exit 1
fi

# Find WiFi interface
echo -e "\n${YELLOW}Step 1: Finding WiFi interface...${NC}"
IFACE=$(iwconfig 2>&1 | grep "IEEE 802.11" | awk '{print $1}' | head -1)

if [ -z "$IFACE" ]; then
    echo -e "${RED}No WiFi interface found!${NC}"
    echo "Please check your WiFi dongle is connected."
    exit 1
fi

echo -e "${GREEN}Found interface: $IFACE${NC}"

# Setup monitor mode
echo -e "\n${YELLOW}Step 2: Setting up monitor mode...${NC}"
ifconfig $IFACE down
iwconfig $IFACE mode monitor
ifconfig $IFACE up
iwconfig $IFACE channel 1

# Verify monitor mode
MODE=$(iwconfig $IFACE 2>&1 | grep "Mode:" | awk '{print $4}')
if [[ $MODE != *"Monitor"* ]]; then
    echo -e "${RED}Failed to enable monitor mode!${NC}"
    exit 1
fi

echo -e "${GREEN}Monitor mode enabled on channel 1${NC}"

# Check if binary exists
PROG="./computer_monitor/c_implementation/unilateral_teleop_adaptive"
if [ ! -f "$PROG" ]; then
    echo -e "\n${YELLOW}Binary not found, compiling...${NC}"
    cd computer_monitor/c_implementation
    gcc -o unilateral_teleop_adaptive unilateral_teleop_adaptive.c -O3 -Wall -lm -lpthread
    cd ../..
    echo -e "${GREEN}Compilation complete${NC}"
fi

# Show instructions
echo -e "\n${GREEN}======================================${NC}"
echo -e "${GREEN}Setup Complete!${NC}"
echo -e "${GREEN}======================================${NC}"
echo ""
echo -e "${YELLOW}Before running:${NC}"
echo "1. Flash ESP32 with motor_rawpacket_benchmark.cpp"
echo "2. Open ESP32 serial monitor"
echo "3. Press 's' to start ESP32 benchmark"
echo ""
echo -e "${YELLOW}Then:${NC}"
echo "Press ENTER to start the PC control program..."
read -r

# Run the program
echo -e "\n${GREEN}Starting adaptive control program...${NC}"
$PROG $IFACE

# Cleanup on exit
echo -e "\n${YELLOW}Restoring WiFi interface to managed mode...${NC}"
ifconfig $IFACE down
iwconfig $IFACE mode managed
ifconfig $IFACE up

echo -e "${GREEN}Done!${NC}"
