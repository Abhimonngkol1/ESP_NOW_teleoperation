#!/bin/bash
# Python vs C Implementation Comparison Test
# Tests both implementations side-by-side with the same WiFi setup

INTERFACE="${1:-wlp1s0}"
TEST_DURATION=10  # seconds per test

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo "╔═══════════════════════════════════════════════════════════════════════╗"
echo "║         PYTHON vs C IMPLEMENTATION COMPARISON TEST                    ║"
echo "╚═══════════════════════════════════════════════════════════════════════╝"
echo ""
echo "Interface: $INTERFACE"
echo "Test duration: ${TEST_DURATION} seconds per test"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo -e "${RED}❌ Please run as root (sudo)${NC}"
    exit 1
fi

# Check WiFi interface exists
if ! ip link show "$INTERFACE" &> /dev/null; then
    echo -e "${RED}❌ Interface $INTERFACE not found!${NC}"
    echo "Available interfaces:"
    ip link show | grep -E "^[0-9]+" | awk '{print $2}' | sed 's/://g'
    exit 1
fi

# Check if monitor mode is already set
echo -e "${BLUE}📡 Checking WiFi status...${NC}"
MODE=$(iwconfig "$INTERFACE" 2>/dev/null | grep -o "Mode:[^ ]*" | cut -d: -f2)
if [ "$MODE" != "Monitor" ]; then
    echo -e "${RED}❌ Interface is not in monitor mode!${NC}"
    echo ""
    echo "Please run the setup script first:"
    echo "  sudo ./prep.sh $INTERFACE"
    echo ""
    exit 1
fi

echo -e "${GREEN}✅ Monitor mode confirmed${NC}"
echo ""

# Current status
echo -e "${BLUE}Current WiFi Status:${NC}"
iwconfig "$INTERFACE" 2>/dev/null | grep -E "(Mode|Frequency)"
echo ""

sleep 1

#=============================================================================
# Test 1: Python Implementation (monitor_with_metrics.py)
#=============================================================================

echo "╔═══════════════════════════════════════════════════════════════════════╗"
echo "║  TEST 1: Python Implementation (monitor_with_metrics.py)             ║"
echo "╚═══════════════════════════════════════════════════════════════════════╝"
echo ""

PYTHON_DIR="/mnt/hgfs/bilateral_teleop/computer_monitor/python_implementation"
PYTHON_SCRIPT="core/monitor_with_metrics.py"

if [ ! -f "$PYTHON_DIR/$PYTHON_SCRIPT" ]; then
    echo -e "${RED}❌ Python script not found: $PYTHON_DIR/$PYTHON_SCRIPT${NC}"
    echo "Skipping Python test..."
    PYTHON_RESULT="NOT_FOUND"
else
    echo -e "${YELLOW}Running Python implementation for ${TEST_DURATION} seconds...${NC}"
    echo "Starting in 2 seconds..."
    sleep 2
    
    cd "$PYTHON_DIR" || exit
    
    # Run Python with timeout
    timeout ${TEST_DURATION} python3 "$PYTHON_SCRIPT" > /tmp/python_test_output.txt 2>&1 &
    PYTHON_PID=$!
    
    # Show progress
    for i in $(seq 1 $TEST_DURATION); do
        echo -ne "\rRunning: $i / ${TEST_DURATION} seconds..."
        sleep 1
    done
    echo ""
    
    # Wait for timeout to kill it
    wait $PYTHON_PID 2>/dev/null
    
    # Extract results
    if [ -f /tmp/python_test_output.txt ]; then
        PYTHON_PACKETS=$(grep -oP "Total.*:\s*\K[0-9]+" /tmp/python_test_output.txt | tail -1)
        PYTHON_RATE=$(grep -oP "[0-9]+\.[0-9]+ pkt/s" /tmp/python_test_output.txt | tail -1 | grep -oP "[0-9]+\.[0-9]+")
        
        if [ -z "$PYTHON_PACKETS" ]; then
            PYTHON_PACKETS=0
        fi
        if [ -z "$PYTHON_RATE" ]; then
            PYTHON_RATE=0
        fi
        
        echo ""
        echo -e "${GREEN}✅ Python test complete${NC}"
        echo "Results:"
        echo "  - Total packets: $PYTHON_PACKETS"
        echo "  - Average rate: $PYTHON_RATE pkt/s"
        
        PYTHON_RESULT="SUCCESS"
    else
        echo -e "${RED}❌ Python test failed (no output)${NC}"
        PYTHON_RESULT="FAILED"
        PYTHON_PACKETS=0
        PYTHON_RATE=0
    fi
fi

echo ""
sleep 2

#=============================================================================
# Test 2: C Implementation (espnow_receiver)
#=============================================================================

echo "╔═══════════════════════════════════════════════════════════════════════╗"
echo "║  TEST 2: C Implementation (espnow_receiver)                           ║"
echo "╚═══════════════════════════════════════════════════════════════════════╝"
echo ""

C_DIR="/mnt/hgfs/bilateral_teleop/computer_monitor/c_implementation"
C_BINARY="espnow_receiver"

if [ ! -f "$C_DIR/$C_BINARY" ]; then
    echo -e "${YELLOW}⚠️  C binary not found. Attempting to compile...${NC}"
    cd "$C_DIR" || exit
    
    if [ -f "compile_all.sh" ]; then
        ./compile_all.sh
    else
        gcc -o espnow_receiver espnow_receiver.c -O3 -Wall
    fi
    
    if [ ! -f "$C_BINARY" ]; then
        echo -e "${RED}❌ C compilation failed${NC}"
        echo "Skipping C test..."
        C_RESULT="NOT_COMPILED"
    fi
fi

if [ -f "$C_DIR/$C_BINARY" ]; then
    echo -e "${YELLOW}Running C implementation for ${TEST_DURATION} seconds...${NC}"
    echo "Starting in 2 seconds..."
    sleep 2
    
    cd "$C_DIR" || exit
    
    # Run C with timeout
    timeout ${TEST_DURATION} ./"$C_BINARY" "$INTERFACE" > /tmp/c_test_output.txt 2>&1 &
    C_PID=$!
    
    # Show progress
    for i in $(seq 1 $TEST_DURATION); do
        echo -ne "\rRunning: $i / ${TEST_DURATION} seconds..."
        sleep 1
    done
    echo ""
    
    # Wait for timeout to kill it
    wait $C_PID 2>/dev/null
    
    # Extract results
    if [ -f /tmp/c_test_output.txt ]; then
        C_PACKETS=$(grep -oP "Total received:\s*\K[0-9]+" /tmp/c_test_output.txt | tail -1)
        C_RATE=$(grep -oP "[0-9]+\.[0-9]+ pkt/s" /tmp/c_test_output.txt | tail -1 | grep -oP "[0-9]+\.[0-9]+" | head -1)
        
        if [ -z "$C_PACKETS" ]; then
            C_PACKETS=0
        fi
        if [ -z "$C_RATE" ]; then
            C_RATE=0
        fi
        
        echo ""
        echo -e "${GREEN}✅ C test complete${NC}"
        echo "Results:"
        echo "  - Total packets: $C_PACKETS"
        echo "  - Average rate: $C_RATE pkt/s"
        
        C_RESULT="SUCCESS"
    else
        echo -e "${RED}❌ C test failed (no output)${NC}"
        C_RESULT="FAILED"
        C_PACKETS=0
        C_RATE=0
    fi
fi

echo ""
sleep 1

#=============================================================================
# Test 3: C Full Bilateral Control (bilateral_teleop_full_c)
#=============================================================================

echo "╔═══════════════════════════════════════════════════════════════════════╗"
echo "║  TEST 3: C Full Bilateral Control (bilateral_teleop_full_c)          ║"
echo "╚═══════════════════════════════════════════════════════════════════════╝"
echo ""

C_FULL_BINARY="bilateral_teleop_full_c"

if [ ! -f "$C_DIR/$C_FULL_BINARY" ]; then
    echo -e "${YELLOW}⚠️  Full bilateral binary not found. Attempting to compile...${NC}"
    cd "$C_DIR" || exit
    
    if [ -f "compile_all.sh" ]; then
        ./compile_all.sh
    else
        gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread
    fi
    
    if [ ! -f "$C_FULL_BINARY" ]; then
        echo -e "${RED}❌ Bilateral teleop compilation failed${NC}"
        echo "Skipping full bilateral test..."
        C_FULL_RESULT="NOT_COMPILED"
    fi
fi

if [ -f "$C_DIR/$C_FULL_BINARY" ]; then
    echo -e "${YELLOW}Running full bilateral teleop for ${TEST_DURATION} seconds...${NC}"
    echo "Starting in 2 seconds..."
    sleep 2
    
    cd "$C_DIR" || exit
    
    # Run with timeout
    timeout ${TEST_DURATION} ./"$C_FULL_BINARY" "$INTERFACE" > /tmp/c_full_test_output.txt 2>&1 &
    C_FULL_PID=$!
    
    # Show progress
    for i in $(seq 1 $TEST_DURATION); do
        echo -ne "\rRunning: $i / ${TEST_DURATION} seconds..."
        sleep 1
    done
    echo ""
    
    # Wait for timeout to kill it
    wait $C_FULL_PID 2>/dev/null
    
    # Extract results
    if [ -f /tmp/c_full_test_output.txt ]; then
        C_FULL_PACKETS=$(grep -oP "RX:\s*\K[0-9]+" /tmp/c_full_test_output.txt | tail -1)
        C_FULL_M1=$(grep -oP "Motor 1:\s*\K[0-9]+" /tmp/c_full_test_output.txt | tail -1)
        C_FULL_M2=$(grep -oP "Motor 2:\s*\K[0-9]+" /tmp/c_full_test_output.txt | tail -1)
        
        if [ -z "$C_FULL_PACKETS" ]; then
            C_FULL_PACKETS=0
        fi
        if [ -z "$C_FULL_M1" ]; then
            C_FULL_M1=0
        fi
        if [ -z "$C_FULL_M2" ]; then
            C_FULL_M2=0
        fi
        
        C_FULL_RATE=$(echo "scale=1; $C_FULL_PACKETS / $TEST_DURATION" | bc)
        
        echo ""
        echo -e "${GREEN}✅ Full bilateral test complete${NC}"
        echo "Results:"
        echo "  - Total packets: $C_FULL_PACKETS"
        echo "  - Motor 1: $C_FULL_M1 packets"
        echo "  - Motor 2: $C_FULL_M2 packets"
        echo "  - Average rate: $C_FULL_RATE pkt/s"
        
        C_FULL_RESULT="SUCCESS"
    else
        echo -e "${RED}❌ Full bilateral test failed (no output)${NC}"
        C_FULL_RESULT="FAILED"
        C_FULL_PACKETS=0
        C_FULL_RATE=0
    fi
fi

echo ""
sleep 1

#=============================================================================
# Final Comparison
#=============================================================================

echo "╔═══════════════════════════════════════════════════════════════════════╗"
echo "║                        COMPARISON RESULTS                             ║"
echo "╚═══════════════════════════════════════════════════════════════════════╝"
echo ""

printf "%-30s %-15s %-15s\n" "Implementation" "Total Packets" "Avg Rate"
printf "%-30s %-15s %-15s\n" "────────────────────────────" "─────────────" "──────────"

if [ "$PYTHON_RESULT" = "SUCCESS" ]; then
    printf "%-30s %-15s %-15s\n" "Python (monitor_with_metrics)" "$PYTHON_PACKETS" "${PYTHON_RATE} pkt/s"
else
    printf "%-30s %-15s %-15s\n" "Python (monitor_with_metrics)" "N/A" "N/A"
fi

if [ "$C_RESULT" = "SUCCESS" ]; then
    printf "%-30s %-15s %-15s\n" "C (espnow_receiver)" "$C_PACKETS" "${C_RATE} pkt/s"
else
    printf "%-30s %-15s %-15s\n" "C (espnow_receiver)" "N/A" "N/A"
fi

if [ "$C_FULL_RESULT" = "SUCCESS" ]; then
    printf "%-30s %-15s %-15s\n" "C (bilateral_teleop_full_c)" "$C_FULL_PACKETS" "${C_FULL_RATE} pkt/s"
else
    printf "%-30s %-15s %-15s\n" "C (bilateral_teleop_full_c)" "N/A" "N/A"
fi

echo ""
echo "╔═══════════════════════════════════════════════════════════════════════╗"
echo "║                           ANALYSIS                                    ║"
echo "╚═══════════════════════════════════════════════════════════════════════╝"
echo ""

# Performance comparison
if [ "$PYTHON_RESULT" = "SUCCESS" ] && [ "$C_RESULT" = "SUCCESS" ]; then
    SPEEDUP=$(echo "scale=2; $C_RATE / $PYTHON_RATE" | bc)
    echo "📊 C is ${SPEEDUP}x faster than Python at packet reception"
fi

# Recommendations
echo ""
echo "💡 Recommendations:"
echo ""

if [ "$C_RESULT" = "SUCCESS" ] && [ "$C_FULL_RESULT" = "SUCCESS" ]; then
    if [ "$C_PACKETS" -gt "$C_FULL_PACKETS" ]; then
        OVERHEAD=$(echo "scale=1; 100 - ($C_FULL_PACKETS * 100 / $C_PACKETS)" | bc)
        echo "  • Control loop overhead: ${OVERHEAD}% packet loss"
        echo "    → This is normal. Control processing takes time."
    fi
fi

if [ "$PYTHON_RESULT" = "SUCCESS" ] && [ $(echo "$PYTHON_RATE < 100" | bc) -eq 1 ]; then
    echo -e "  • ${YELLOW}Python rate is low (< 100 pkt/s)${NC}"
    echo "    → Check: Are ESP32s transmitting? Is WiFi in monitor mode?"
fi

if [ "$C_RESULT" = "SUCCESS" ] && [ $(echo "$C_RATE < 100" | bc) -eq 1 ]; then
    echo -e "  • ${RED}C rate is low (< 100 pkt/s) - Hardware issue!${NC}"
    echo "    → WiFi dongle problem or ESP32 not transmitting"
fi

if [ "$PYTHON_RESULT" = "SUCCESS" ] && [ $(echo "$PYTHON_RATE > 400" | bc) -eq 1 ]; then
    echo -e "  • ${GREEN}Python performing well! (> 400 pkt/s)${NC}"
    echo "    → Use Python for daily monitoring and data collection"
fi

if [ "$C_RESULT" = "SUCCESS" ] && [ $(echo "$C_RATE > 800" | bc) -eq 1 ]; then
    echo -e "  • ${GREEN}C performing excellently! (> 800 pkt/s)${NC}"
    echo "    → System capable of high-performance operation"
fi

echo ""
echo "📂 Detailed outputs saved to:"
echo "  - /tmp/python_test_output.txt"
echo "  - /tmp/c_test_output.txt"
echo "  - /tmp/c_full_test_output.txt"
echo ""

echo "✅ Comparison test complete!"
echo ""
echo "Next steps:"
echo "  1. If rates are good (>400 pkt/s): System is working well!"
echo "  2. If rates are low (<100 pkt/s): Check ESP32 and WiFi setup"
echo "  3. For daily use: Python monitor_with_metrics.py is recommended"
echo "  4. For performance: C bilateral_teleop_full_c is fastest"
echo ""
