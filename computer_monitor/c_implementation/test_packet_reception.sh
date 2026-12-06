#!/bin/bash
# Diagnostic Test Suite for Bilateral Teleoperation Packet Reception
# This script helps identify if packet drops are due to hardware or software

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

INTERFACE="${1:-wlp1s0}"
TEST_DURATION=10

echo "=========================================="
echo "Bilateral Teleoperation Diagnostic Suite"
echo "=========================================="
echo ""
echo "Interface: $INTERFACE"
echo "Test duration: ${TEST_DURATION}s per test"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo -e "${RED}ERROR: This script must be run as root${NC}"
    echo "Usage: sudo $0 [interface]"
    exit 1
fi

# Check if interface exists
if ! ip link show "$INTERFACE" > /dev/null 2>&1; then
    echo -e "${RED}ERROR: Interface $INTERFACE does not exist${NC}"
    echo "Available interfaces:"
    ip link show | grep -E "^[0-9]+:" | awk '{print "  - " $2}' | sed 's/:$//'
    exit 1
fi

# Check if monitor mode is already set
check_monitor_mode() {
    echo -e "${BLUE}Checking WiFi status...${NC}"
    MODE=$(iwconfig "$INTERFACE" 2>/dev/null | grep -o "Mode:[^ ]*" | cut -d: -f2)
    if [ "$MODE" != "Monitor" ]; then
        echo -e "${RED}ERROR: Interface is not in monitor mode!${NC}"
        echo ""
        echo "Please run the setup script first:"
        echo "  cd /mnt/hgfs/bilateral_teleop"
        echo "  sudo ./prep.sh $INTERFACE"
        echo ""
        exit 1
    fi
    echo -e "${GREEN}✓ Monitor mode confirmed${NC}"
    echo ""
}

# Function to run a test
run_test() {
    local test_name="$1"
    local executable="$2"
    local description="$3"
    
    echo "=========================================="
    echo "TEST: $test_name"
    echo "=========================================="
    echo "$description"
    echo ""
    echo "Starting test... (will run for ${TEST_DURATION}s)"
    echo "Press Ctrl+C after observing the output"
    echo ""
    
    if [ ! -f "$executable" ]; then
        echo -e "${RED}ERROR: $executable not found. Compile it first:${NC}"
        echo "  make $executable"
        return 1
    fi
    
    # Run the test
    timeout ${TEST_DURATION}s "./$executable" "$INTERFACE" || true
    
    echo ""
    echo -e "${YELLOW}Test completed. Review the output above.${NC}"
    echo ""
    read -p "Press Enter to continue to next test..."
    echo ""
}

# Main test sequence
echo "=========================================="
echo "STEP 1: Verify WiFi Interface"
echo "=========================================="
check_monitor_mode

echo "=========================================="
echo "TEST SEQUENCE"
echo "=========================================="
echo ""
echo "We will run 3 tests in order:"
echo ""
echo "1. BASELINE TEST (linuxespnow_receive_enhanced)"
echo "   - Tests raw packet reception capability"
echo "   - Minimal processing overhead"
echo "   - If this drops packets → hardware/WiFi issue"
echo ""
echo "2. PARSING TEST (espnow_receiver)"
echo "   - Tests packet reception + data parsing"
echo "   - Extracts MotorState from packets"
echo "   - If this drops packets → parsing overhead issue"
echo ""
echo "3. FULL SYSTEM TEST (bilateral_teleop_full_c)"
echo "   - Your complete control system"
echo "   - Includes Kalman filter, control loop, logging"
echo "   - If this drops packets → control loop overhead"
echo ""
read -p "Ready to start tests? (y/n) " -n 1 -r
echo
if [[ ! $REPLY =~ ^[Yy]$ ]]; then
    echo "Exiting."
    exit 0
fi
echo ""

# Test 1: Baseline
run_test "1. BASELINE TEST" \
         "linuxespnow_receive_enhanced" \
         "This test uses the original Linux-ESPNOW code with statistics.
It has minimal processing - just receives and counts packets.
Watch the packet rate. Does it stay constant or drop after a few seconds?"

# Test 2: Parsing
run_test "2. PARSING TEST" \
         "espnow_receiver" \
         "This test adds MotorState parsing to packet reception.
Watch the packet rate. Is it still stable?
This tells us if parsing overhead is causing issues."

# Test 3: Full system
run_test "3. FULL SYSTEM TEST" \
         "bilateral_teleop_full_c" \
         "This is your complete bilateral teleoperation system.
It includes Kalman filtering, control loop, and CSV logging.
Watch the packet rate and any error messages.
This shows the real-world performance."

# Summary
echo "=========================================="
echo "DIAGNOSTIC SUMMARY"
echo "=========================================="
echo ""
echo "Based on the test results, here's how to interpret them:"
echo ""
echo -e "${GREEN}✓ All tests stable${NC}"
echo "  → System is working correctly!"
echo "  → No packet loss issues"
echo ""
echo -e "${YELLOW}✓ Test 1 stable, Test 2 stable, Test 3 drops${NC}"
echo "  → Control loop is too slow"
echo "  → Recommendations:"
echo "    - Reduce control loop frequency (250Hz → 125Hz)"
echo "    - Disable CSV logging temporarily"
echo "    - Optimize Kalman filter code"
echo "    - Check CPU usage during operation"
echo ""
echo -e "${YELLOW}✓ Test 1 stable, Test 2 drops, Test 3 drops${NC}"
echo "  → Parsing overhead is too high (unlikely)"
echo "  → Recommendations:"
echo "    - Check packet size expectations"
echo "    - Verify MotorState struct alignment"
echo ""
echo -e "${RED}✗ Test 1 drops, all others drop${NC}"
echo "  → HARDWARE/SYSTEM ISSUE"
echo "  → Recommendations:"
echo "    - Check WiFi dongle for overheating"
echo "    - Try different WiFi channel (less interference)"
echo "    - Check for other WiFi devices causing interference"
echo "    - Try different WiFi dongle"
echo "    - Check ESP32 transmission power/rate"
echo "    - Monitor system resources (top/htop)"
echo ""
echo "=========================================="
echo ""
echo "For more information, see:"
echo "  - CODE_COMPARISON.md (explanation of differences)"
echo "  - README.md (troubleshooting guide)"
echo ""
