#!/bin/bash
#
# Setup and Run Adaptive Unilateral Control
#

set -e

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

clear
echo -e "${BLUE}============================================================${NC}"
echo -e "${BLUE}     Adaptive Unilateral Control - Setup & Run${NC}"
echo -e "${BLUE}============================================================${NC}"

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo -e "${RED}❌ Please run as root: sudo $0${NC}"
    exit 1
fi

# Find WiFi interface
echo -e "\n${YELLOW}[1/5] Finding WiFi interface...${NC}"
IFACE=$(iwconfig 2>&1 | grep "IEEE 802.11" | awk '{print $1}' | head -1)

if [ -z "$IFACE" ]; then
    echo -e "${RED}❌ No WiFi interface found!${NC}"
    echo "Please check your WiFi dongle is connected."
    exit 1
fi

echo -e "${GREEN}✓ Found interface: ${IFACE}${NC}"

# Show current mode
CURRENT_MODE=$(iwconfig $IFACE 2>&1 | grep "Mode:" | awk '{print $4}')
echo -e "  Current: ${CURRENT_MODE}"

# Setup monitor mode
echo -e "\n${YELLOW}[2/5] Setting up monitor mode...${NC}"
ifconfig $IFACE down
iwconfig $IFACE mode monitor
ifconfig $IFACE up
iwconfig $IFACE channel 1

# Verify monitor mode
MODE=$(iwconfig $IFACE 2>&1 | grep "Mode:" | awk '{print $4}')
if [[ $MODE != *"Monitor"* ]]; then
    echo -e "${RED}❌ Failed to enable monitor mode!${NC}"
    exit 1
fi

CHANNEL=$(iwconfig $IFACE 2>&1 | grep "Frequency" | awk '{print $2}')
echo -e "${GREEN}✓ Monitor mode enabled${NC}"
echo -e "  Mode: ${MODE}"
echo -e "  Channel: ${CHANNEL}"

# Check if binary exists
echo -e "\n${YELLOW}[3/5] Checking program binary...${NC}"
cd /mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation

if [ ! -f "unilateral_teleop_adaptive" ]; then
    echo -e "${YELLOW}  Binary not found, compiling...${NC}"
    gcc -o unilateral_teleop_adaptive unilateral_teleop_adaptive.c -O3 -Wall -lm -lpthread
    echo -e "${GREEN}✓ Compilation complete${NC}"
else
    echo -e "${GREEN}✓ Binary exists${NC}"
fi

# Show ESP32 instructions
echo -e "\n${BLUE}============================================================${NC}"
echo -e "${YELLOW}[4/5] ESP32 Setup Instructions${NC}"
echo -e "${BLUE}============================================================${NC}"
echo ""
echo -e "${YELLOW}On your ESP32:${NC}"
echo "  1. Flash with: motor_rawpacket_benchmark.cpp"
echo "  2. Open serial monitor: pio device monitor"
echo "  3. Press 's' to start benchmark"
echo ""
echo -e "${YELLOW}ESP32 will cycle through:${NC}"
echo "  • 250 Hz  (30 sec)"
echo "  • 500 Hz  (30 sec)"
echo "  • 750 Hz  (30 sec) ⭐"
echo "  • 1000 Hz (30 sec) ⭐"
echo "  • 1250 Hz (30 sec) ⭐"
echo "  • 1500 Hz (30 sec) ⭐"
echo ""
echo -e "${GREEN}PC will auto-detect and adapt to each rate!${NC}"
echo ""
echo -e "${BLUE}============================================================${NC}"
echo -e "${YELLOW}Ready to start?${NC}"
echo "Press ENTER when ESP32 benchmark is running..."
read -r

# Run the program
echo -e "\n${YELLOW}[5/5] Starting adaptive control program...${NC}"
echo -e "${BLUE}============================================================${NC}"
echo ""

./unilateral_teleop_adaptive $IFACE

# Cleanup on exit
echo -e "\n\n${YELLOW}Cleaning up...${NC}"
ifconfig $IFACE down
iwconfig $IFACE mode managed
ifconfig $IFACE up

echo -e "${GREEN}✓ WiFi interface restored to managed mode${NC}"
echo -e "${GREEN}✓ Done!${NC}"
