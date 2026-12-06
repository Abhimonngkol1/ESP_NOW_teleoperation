#!/bin/bash

#
# Compare Raw Socket vs Gateway Architecture
#
# Runs both architectures for 60 seconds each and compares:
# - Packet loss rate
# - Latency
# - CPU usage
#
# Usage: 
#   sudo ./compare_architectures.sh <wifi_interface> <serial_device>
#   sudo ./compare_architectures.sh rawsocket <wifi_interface>
#   sudo ./compare_architectures.sh gateway <serial_device>
#   sudo ./compare_architectures.sh compare
#
# Examples:
#   sudo ./compare_architectures.sh wlp1s0 /dev/ttyUSB1        # Run both (if you have enough USB ports)
#   sudo ./compare_architectures.sh rawsocket wlp1s0           # Run only raw socket
#   sudo ./compare_architectures.sh gateway /dev/ttyUSB1       # Run only gateway
#   sudo ./compare_architectures.sh compare                    # Compare previous results
#

# Check command type
if [ "$#" -eq 1 ]; then
    if [ "$1" == "compare" ]; then
        MODE="compare"
    else
        echo "Usage: sudo $0 <wifi_interface> <serial_device>"
        echo "   OR: sudo $0 rawsocket <wifi_interface>"
        echo "   OR: sudo $0 gateway <serial_device>"
        echo "   OR: sudo $0 compare"
        exit 1
    fi
elif [ "$#" -eq 2 ]; then
    if [ "$1" == "rawsocket" ]; then
        MODE="rawsocket"
        WIFI_INTERFACE=$2
    elif [ "$1" == "gateway" ]; then
        MODE="gateway"
        SERIAL_DEVICE=$2
    else
        MODE="both"
        WIFI_INTERFACE=$1
        SERIAL_DEVICE=$2
    fi
else
    echo "Usage: sudo $0 <wifi_interface> <serial_device>"
    echo "   OR: sudo $0 rawsocket <wifi_interface>"
    echo "   OR: sudo $0 gateway <serial_device>"
    echo "   OR: sudo $0 compare"
    exit 1
fi

TEST_DURATION=60  # Test duration in seconds

# ============================================================================
# HEADER
# ============================================================================

if [ "$MODE" == "compare" ]; then
    echo "========================================================================"
    echo "ESP-NOW Architecture Comparison - Comparing Results"
    echo "========================================================================"
    echo ""
else
    echo "========================================================================"
    echo "ESP-NOW Architecture Comparison"
    echo "========================================================================"
    if [ "$MODE" == "rawsocket" ]; then
        echo "Mode:           Raw Socket Only"
        echo "WiFi Interface: $WIFI_INTERFACE"
    elif [ "$MODE" == "gateway" ]; then
        echo "Mode:           Gateway Only"
        echo "Serial Device:  $SERIAL_DEVICE"
    else
        echo "Mode:           Both Architectures"
        echo "WiFi Interface: $WIFI_INTERFACE"
        echo "Serial Device:  $SERIAL_DEVICE"
    fi
    echo "Test Duration:  ${TEST_DURATION}s per architecture"
    echo "========================================================================"
    echo ""
fi

# Check if programs are compiled
if [ "$MODE" != "compare" ]; then
    if [ "$MODE" == "rawsocket" ] || [ "$MODE" == "both" ]; then
        if [ ! -f "./bilateral_teleop_full_c" ]; then
            echo "Compiling bilateral_teleop_full_c..."
            gcc -o bilateral_teleop_full_c bilateral_teleop_full_c.c -O3 -Wall -lm -lpthread
        fi
    fi
    
    if [ "$MODE" == "gateway" ] || [ "$MODE" == "both" ]; then
        if [ ! -f "./bilateral_teleop_gateway" ]; then
            echo "Compiling bilateral_teleop_gateway..."
            gcc -o bilateral_teleop_gateway bilateral_teleop_gateway.c -O3 -Wall -lm -lpthread
        fi
    fi
    
    echo "✅ Programs compiled"
    echo ""
fi

# ============================================================================
# TEST 1: Raw Socket Architecture (Direct WiFi Reception)
# ============================================================================

if [ "$MODE" == "rawsocket" ] || [ "$MODE" == "both" ]; then
    echo "========================================================================"
    echo "TEST 1: Raw Socket Architecture (Direct WiFi Reception)"
    echo "========================================================================"
    echo "Setup: Motor ESP32s → WiFi → Computer (monitor mode)"
    echo ""
    echo "📝 IMPORTANT: Please set WiFi to monitor mode BEFORE running this test:"
    echo "   sudo ifconfig $WIFI_INTERFACE down"
    echo "   sudo iwconfig $WIFI_INTERFACE mode monitor"
    echo "   sudo ifconfig $WIFI_INTERFACE up"
    echo "   sudo iwconfig $WIFI_INTERFACE channel 1"
    echo ""
    echo "📝 NOTE: Make sure your ESP32 motors are powered and transmitting!"
    echo "         Both motor ESP32s should be connected via USB."
    echo ""
    read -p "Press ENTER when WiFi is in monitor mode and ESP32 motors are ready..."
    
    echo ""
    echo "Running raw socket test for ${TEST_DURATION} seconds..."
    echo "⏱️  Test starting... (Press Ctrl+C anytime to stop)"
    echo ""
    
    # Start the test in background
    ./bilateral_teleop_full_c $WIFI_INTERFACE > /tmp/raw_socket_test.log 2>&1 &
    TEST_PID=$!
    
    # Wait for specified duration with countdown
    for i in $(seq $TEST_DURATION -5 1); do
        if ! kill -0 $TEST_PID 2>/dev/null; then
            echo "⚠️  Program stopped unexpectedly"
            break
        fi
        echo -ne "\r⏱️  Time remaining: ${i}s   "
        sleep 5
    done
    
    # Kill the process if still running
    if kill -0 $TEST_PID 2>/dev/null; then
        echo -ne "\r⏹️  Stopping test...                    "
        kill -SIGINT $TEST_PID 2>/dev/null
        sleep 2
        # Force kill if still alive
        if kill -0 $TEST_PID 2>/dev/null; then
            kill -9 $TEST_PID 2>/dev/null
        fi
    fi
    
    echo ""
    echo "✅ Test stopped"

    # Extract statistics from log (using the [elapsed] status line format)
    RAW_TOTAL_RX=$(grep -oP '\[\d+\] RX: \K\d+' /tmp/raw_socket_test.log | tail -1)
    RAW_MOTOR1_PKTS=$(grep "Packets:" /tmp/raw_socket_test.log | grep -A 5 "Motor 1:" | grep "Packets:" | tail -1 | awk '{print $2}')
    RAW_MOTOR1_LOSS=$(grep "Lost:" /tmp/raw_socket_test.log | grep -A 5 "Motor 1:" | grep "Lost:" | tail -1 | awk '{print $2}')
    RAW_MOTOR2_PKTS=$(grep "Packets:" /tmp/raw_socket_test.log | grep -A 5 "Motor 2:" | grep "Packets:" | tail -1 | awk '{print $2}')
    RAW_MOTOR2_LOSS=$(grep "Lost:" /tmp/raw_socket_test.log | grep -A 5 "Motor 2:" | grep "Lost:" | tail -1 | awk '{print $2}')
    RAW_PARSE_ERR=$(grep -oP 'Errors: \K\d+' /tmp/raw_socket_test.log | tail -1)
    RAW_RTT=$(grep -oP 'RTT: \K[\d.]+' /tmp/raw_socket_test.log | tail -1)
    RAW_POS_ERR=$(grep -oP 'PosErr: \K[\d.]+' /tmp/raw_socket_test.log | tail -1)
    RAW_VEL_ERR=$(grep -oP 'VelErr: \K[\d.]+' /tmp/raw_socket_test.log | tail -1)
    
    # Calculate packet loss percentage
    if [ ! -z "$RAW_MOTOR1_PKTS" ] && [ "$RAW_MOTOR1_PKTS" -gt 0 ]; then
        RAW_MOTOR1_LOSS_PCT=$(echo "scale=2; ($RAW_MOTOR1_LOSS / ($RAW_MOTOR1_PKTS + $RAW_MOTOR1_LOSS)) * 100" | bc)
    else
        RAW_MOTOR1_LOSS_PCT="N/A"
    fi
    
    if [ ! -z "$RAW_MOTOR2_PKTS" ] && [ "$RAW_MOTOR2_PKTS" -gt 0 ]; then
        RAW_MOTOR2_LOSS_PCT=$(echo "scale=2; ($RAW_MOTOR2_LOSS / ($RAW_MOTOR2_PKTS + $RAW_MOTOR2_LOSS)) * 100" | bc)
    else
        RAW_MOTOR2_LOSS_PCT="N/A"
    fi
    
    echo ""
    echo "✅ Raw Socket Test Complete!"
    echo ""
    echo "Raw Socket Results:"
    echo "  Total packets:     $RAW_TOTAL_RX"
    echo "  Motor 1 loss:      $RAW_MOTOR1_LOSS packets ($RAW_MOTOR1_LOSS_PCT%)"
    echo "  Motor 2 loss:      $RAW_MOTOR2_LOSS packets ($RAW_MOTOR2_LOSS_PCT%)"
    echo "  Parse errors:      $RAW_PARSE_ERR"
    echo "  Avg RTT:           $RAW_RTT ms"
    echo "  Pos error:         $RAW_POS_ERR rad"
    echo "  Vel error:         $RAW_VEL_ERR rad/s"
    echo ""
    echo "📁 Results saved to: /tmp/raw_socket_test.log"
    echo ""
    
    # Note: WiFi mode reset is now manual
    echo "📝 Remember to reset WiFi to managed mode when done:"
    echo "   sudo ifconfig $WIFI_INTERFACE down"
    echo "   sudo iwconfig $WIFI_INTERFACE mode managed"
    echo "   sudo ifconfig $WIFI_INTERFACE up"
    echo ""
    
    sleep 1
    
    if [ "$MODE" == "rawsocket" ]; then
        echo ""
        echo "========================================================================"
        echo "Raw socket test complete!"
        echo ""
        echo "📝 Next steps:"
        echo "   1. Disconnect motor ESP32s from USB"
        echo "   2. Flash gateway firmware to spare ESP32"
        echo "   3. Connect gateway ESP32 via USB"
        echo "   4. Connect motor ESP32s to power (no USB needed)"
        echo "   5. Run: sudo $0 gateway /dev/ttyUSB1"
        echo "   6. Then run: sudo $0 compare"
        echo "========================================================================"
        exit 0
    fi
fi

# ============================================================================
# TEST 2: Gateway Architecture (USB Serial)
# ============================================================================

if [ "$MODE" == "gateway" ] || [ "$MODE" == "both" ]; then
    echo "========================================================================"
    echo "TEST 2: Gateway Architecture (USB Serial)"
    echo "========================================================================"
    echo "Setup: Motor ESP32s → ESP-NOW → Gateway ESP32 → USB → Computer"
    echo ""
    echo "📝 INSTRUCTIONS:"
    echo "   1. Flash espnow_gateway.cpp to a spare ESP32"
    echo "   2. Connect gateway ESP32 via USB to $SERIAL_DEVICE"
    echo "   3. Power motor ESP32s (can use external power, USB not required)"
    echo "   4. Verify gateway shows up: ls -la $SERIAL_DEVICE"
    echo ""
    read -p "Press ENTER when gateway ESP32 is ready (or Ctrl+C to skip)..."
    
    echo ""
    echo "Running gateway test for ${TEST_DURATION} seconds..."
    echo "⏱️  Test starting... (Press Ctrl+C anytime to stop)"
    echo ""
    
    # Start the test in background
    ./bilateral_teleop_gateway $SERIAL_DEVICE > /tmp/gateway_test.log 2>&1 &
    TEST_PID=$!
    
    # Wait for specified duration with countdown
    for i in $(seq $TEST_DURATION -5 1); do
        if ! kill -0 $TEST_PID 2>/dev/null; then
            echo "⚠️  Program stopped unexpectedly"
            break
        fi
        echo -ne "\r⏱️  Time remaining: ${i}s   "
        sleep 5
    done
    
    # Kill the process if still running
    if kill -0 $TEST_PID 2>/dev/null; then
        echo -ne "\r⏹️  Stopping test...                    "
        kill -SIGINT $TEST_PID 2>/dev/null
        sleep 2
        # Force kill if still alive
        if kill -0 $TEST_PID 2>/dev/null; then
            kill -9 $TEST_PID 2>/dev/null
        fi
    fi
    
    echo ""
    echo "✅ Test stopped"

    # Extract statistics from log (matching raw socket format)
    GW_TOTAL_RX=$(grep -oP '\[\d+\] RX: \K\d+' /tmp/gateway_test.log | tail -1)
    GW_MOTOR1_PKTS=$(grep "Packets:" /tmp/gateway_test.log | grep -A 5 "Motor 1:" | grep "Packets:" | tail -1 | awk '{print $2}')
    GW_MOTOR1_LOSS=$(grep "Lost:" /tmp/gateway_test.log | grep -A 5 "Motor 1:" | grep "Lost:" | tail -1 | awk '{print $2}')
    GW_MOTOR2_PKTS=$(grep "Packets:" /tmp/gateway_test.log | grep -A 5 "Motor 2:" | grep "Packets:" | tail -1 | awk '{print $2}')
    GW_MOTOR2_LOSS=$(grep "Lost:" /tmp/gateway_test.log | grep -A 5 "Motor 2:" | grep "Lost:" | tail -1 | awk '{print $2}')
    GW_PARSE_ERR=$(grep -oP 'Errors: \K\d+' /tmp/gateway_test.log | tail -1)
    GW_RTT=$(grep -oP 'RTT: \K[\d.]+' /tmp/gateway_test.log | tail -1)
    GW_POS_ERR=$(grep -oP 'PosErr: \K[\d.]+' /tmp/gateway_test.log | tail -1)
    GW_VEL_ERR=$(grep -oP 'VelErr: \K[\d.]+' /tmp/gateway_test.log | tail -1)
    
    # Calculate packet loss percentage
    if [ ! -z "$GW_MOTOR1_PKTS" ] && [ "$GW_MOTOR1_PKTS" -gt 0 ]; then
        GW_MOTOR1_LOSS_PCT=$(echo "scale=2; ($GW_MOTOR1_LOSS / ($GW_MOTOR1_PKTS + $GW_MOTOR1_LOSS)) * 100" | bc)
    else
        GW_MOTOR1_LOSS_PCT="N/A"
    fi
    
    if [ ! -z "$GW_MOTOR2_PKTS" ] && [ "$GW_MOTOR2_PKTS" -gt 0 ]; then
        GW_MOTOR2_LOSS_PCT=$(echo "scale=2; ($GW_MOTOR2_LOSS / ($GW_MOTOR2_PKTS + $GW_MOTOR2_LOSS)) * 100" | bc)
    else
        GW_MOTOR2_LOSS_PCT="N/A"
    fi
    
    echo ""
    echo "✅ Gateway Test Complete!"
    echo ""
    echo "Gateway Results:"
    echo "  Total packets:     $GW_TOTAL_RX"
    echo "  Motor 1 loss:      $GW_MOTOR1_LOSS packets ($GW_MOTOR1_LOSS_PCT%)"
    echo "  Motor 2 loss:      $GW_MOTOR2_LOSS packets ($GW_MOTOR2_LOSS_PCT%)"
    echo "  Parse errors:      $GW_PARSE_ERR"
    echo "  Avg RTT:           $GW_RTT ms"
    echo "  Pos error:         $GW_POS_ERR rad"
    echo "  Vel error:         $GW_VEL_ERR rad/s"
    echo ""
    echo "📁 Results saved to: /tmp/gateway_test.log"
    echo ""
    
    if [ "$MODE" == "gateway" ]; then
        echo ""
        echo "========================================================================"
        echo "Gateway test complete!"
        echo ""
        echo "📝 Next step:"
        echo "   Run comparison: sudo $0 compare"
        echo "========================================================================"
        exit 0
    fi
fi

# ============================================================================
# COMPARISON SUMMARY
# ============================================================================

if [ "$MODE" == "compare" ] || [ "$MODE" == "both" ]; then
    # Load results from log files if running compare mode
    if [ "$MODE" == "compare" ]; then
        if [ ! -f "/tmp/raw_socket_test.log" ]; then
            echo "❌ ERROR: Raw socket results not found (/tmp/raw_socket_test.log)"
            echo "   Please run: sudo $0 rawsocket <wifi_interface> first"
            exit 1
        fi
        
        if [ ! -f "/tmp/gateway_test.log" ]; then
            echo "❌ ERROR: Gateway results not found (/tmp/gateway_test.log)"
            echo "   Please run: sudo $0 gateway <serial_device> first"
            exit 1
        fi
        
        # Extract raw socket results
        RAW_TOTAL_RX=$(grep -oP '\[\d+\] RX: \K\d+' /tmp/raw_socket_test.log | tail -1)
        RAW_MOTOR1_PKTS=$(grep "Packets:" /tmp/raw_socket_test.log | grep -A 5 "Motor 1:" | grep "Packets:" | tail -1 | awk '{print $2}')
        RAW_MOTOR1_LOSS=$(grep "Lost:" /tmp/raw_socket_test.log | grep -A 5 "Motor 1:" | grep "Lost:" | tail -1 | awk '{print $2}')
        RAW_MOTOR2_PKTS=$(grep "Packets:" /tmp/raw_socket_test.log | grep -A 5 "Motor 2:" | grep "Packets:" | tail -1 | awk '{print $2}')
        RAW_MOTOR2_LOSS=$(grep "Lost:" /tmp/raw_socket_test.log | grep -A 5 "Motor 2:" | grep "Lost:" | tail -1 | awk '{print $2}')
        RAW_PARSE_ERR=$(grep -oP 'Errors: \K\d+' /tmp/raw_socket_test.log | tail -1)
        RAW_RTT=$(grep -oP 'RTT: \K[\d.]+' /tmp/raw_socket_test.log | tail -1)
        RAW_POS_ERR=$(grep -oP 'PosErr: \K[\d.]+' /tmp/raw_socket_test.log | tail -1)
        RAW_VEL_ERR=$(grep -oP 'VelErr: \K[\d.]+' /tmp/raw_socket_test.log | tail -1)
        
        if [ ! -z "$RAW_MOTOR1_PKTS" ] && [ "$RAW_MOTOR1_PKTS" -gt 0 ]; then
            RAW_MOTOR1_LOSS_PCT=$(echo "scale=2; ($RAW_MOTOR1_LOSS / ($RAW_MOTOR1_PKTS + $RAW_MOTOR1_LOSS)) * 100" | bc)
        else
            RAW_MOTOR1_LOSS_PCT="N/A"
        fi
        
        if [ ! -z "$RAW_MOTOR2_PKTS" ] && [ "$RAW_MOTOR2_PKTS" -gt 0 ]; then
            RAW_MOTOR2_LOSS_PCT=$(echo "scale=2; ($RAW_MOTOR2_LOSS / ($RAW_MOTOR2_PKTS + $RAW_MOTOR2_LOSS)) * 100" | bc)
        else
            RAW_MOTOR2_LOSS_PCT="N/A"
        fi
        
        # Extract gateway results
        GW_TOTAL_RX=$(grep -oP '\[\d+\] RX: \K\d+' /tmp/gateway_test.log | tail -1)
        GW_MOTOR1_PKTS=$(grep "Packets:" /tmp/gateway_test.log | grep -A 5 "Motor 1:" | grep "Packets:" | tail -1 | awk '{print $2}')
        GW_MOTOR1_LOSS=$(grep "Lost:" /tmp/gateway_test.log | grep -A 5 "Motor 1:" | grep "Lost:" | tail -1 | awk '{print $2}')
        GW_MOTOR2_PKTS=$(grep "Packets:" /tmp/gateway_test.log | grep -A 5 "Motor 2:" | grep "Packets:" | tail -1 | awk '{print $2}')
        GW_MOTOR2_LOSS=$(grep "Lost:" /tmp/gateway_test.log | grep -A 5 "Motor 2:" | grep "Lost:" | tail -1 | awk '{print $2}')
        GW_PARSE_ERR=$(grep -oP 'Errors: \K\d+' /tmp/gateway_test.log | tail -1)
        GW_RTT=$(grep -oP 'RTT: \K[\d.]+' /tmp/gateway_test.log | tail -1)
        GW_POS_ERR=$(grep -oP 'PosErr: \K[\d.]+' /tmp/gateway_test.log | tail -1)
        GW_VEL_ERR=$(grep -oP 'VelErr: \K[\d.]+' /tmp/gateway_test.log | tail -1)
        
        if [ ! -z "$GW_MOTOR1_PKTS" ] && [ "$GW_MOTOR1_PKTS" -gt 0 ]; then
            GW_MOTOR1_LOSS_PCT=$(echo "scale=2; ($GW_MOTOR1_LOSS / ($GW_MOTOR1_PKTS + $GW_MOTOR1_LOSS)) * 100" | bc)
        else
            GW_MOTOR1_LOSS_PCT="N/A"
        fi
        
        if [ ! -z "$GW_MOTOR2_PKTS" ] && [ "$GW_MOTOR2_PKTS" -gt 0 ]; then
            GW_MOTOR2_LOSS_PCT=$(echo "scale=2; ($GW_MOTOR2_LOSS / ($GW_MOTOR2_PKTS + $GW_MOTOR2_LOSS)) * 100" | bc)
        else
            GW_MOTOR2_LOSS_PCT="N/A"
        fi
    fi
    
    echo ""
    echo "========================================================================"
    echo "COMPARISON SUMMARY"
    echo "========================================================================"
    echo ""
    printf "%-25s | %-20s | %-20s\n" "Metric" "Raw Socket" "Gateway"
    echo "------------------------------------------------------------------------"
    printf "%-25s | %-20s | %-20s\n" "Total Packets" "$RAW_TOTAL_RX" "$GW_TOTAL_RX"
    printf "%-25s | %-20s | %-20s\n" "Motor 1 Loss Rate" "$RAW_MOTOR1_LOSS_PCT%" "$GW_MOTOR1_LOSS_PCT%"
    printf "%-25s | %-20s | %-20s\n" "Motor 2 Loss Rate" "$RAW_MOTOR2_LOSS_PCT%" "$GW_MOTOR2_LOSS_PCT%"
    printf "%-25s | %-20s | %-20s\n" "Parse Errors" "$RAW_PARSE_ERR" "$GW_PARSE_ERR"
    printf "%-25s | %-20s | %-20s\n" "Avg RTT (ms)" "$RAW_RTT" "$GW_RTT"
    printf "%-25s | %-20s | %-20s\n" "Position Error (rad)" "$RAW_POS_ERR" "$GW_POS_ERR"
    printf "%-25s | %-20s | %-20s\n" "Velocity Error (rad/s)" "$RAW_VEL_ERR" "$GW_VEL_ERR"
    echo "========================================================================"
    echo ""
    
    # Determine winner
    echo "ANALYSIS:"
    echo ""
    
    # Compare packet loss
    if [ ! -z "$RAW_MOTOR1_LOSS_PCT" ] && [ ! -z "$GW_MOTOR1_LOSS_PCT" ] && \
       [ "$RAW_MOTOR1_LOSS_PCT" != "N/A" ] && [ "$GW_MOTOR1_LOSS_PCT" != "N/A" ]; then
        
        DIFF=$(echo "$RAW_MOTOR1_LOSS_PCT - $GW_MOTOR1_LOSS_PCT" | bc)
        if [ ! -z "$DIFF" ] && (( $(echo "$RAW_MOTOR1_LOSS_PCT > 0" | bc -l) )); then
            IMPROVEMENT=$(echo "scale=1; ($DIFF / $RAW_MOTOR1_LOSS_PCT) * 100" | bc)
        else
            IMPROVEMENT="0"
        fi
        
        if (( $(echo "$DIFF > 5" | bc -l) )); then
            echo "✅ Gateway has ${IMPROVEMENT}% lower packet loss than raw socket!"
            echo "   Recommendation: Use gateway architecture for production."
        elif (( $(echo "$DIFF < -5" | bc -l) )); then
            echo "⚠️  Raw socket has better packet loss than gateway by ${IMPROVEMENT#-}%"
            echo "   Analysis: Collision may be happening at RF layer, not receiver."
            echo "   Recommendation: Both architectures limited by ESP-NOW protocol."
        else
            echo "⚡ Both architectures have similar packet loss (~${RAW_MOTOR1_LOSS_PCT}%)"
            echo "   Analysis: Collision occurs before receiver processing."
            echo "   Recommendation: Use gateway for simplicity and portability."
        fi
    else
        echo "⚠️  Unable to calculate packet loss comparison (missing data)"
    fi
    
    echo ""
    echo "Full logs saved to:"
    echo "  Raw Socket: /tmp/raw_socket_test.log"
    echo "  Gateway:    /tmp/gateway_test.log"
    echo ""
    echo "========================================================================"
    echo "Test complete!"
    echo "========================================================================"
fi
