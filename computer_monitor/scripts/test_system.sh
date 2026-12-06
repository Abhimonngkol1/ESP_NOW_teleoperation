#!/bin/bash
# Test script for bilateral_teleop_full_c
# Verifies that everything is set up correctly

echo "========================================================================"
echo "Bilateral Teleoperation - System Test"
echo "========================================================================"
echo ""

PASS=0
FAIL=0

# Test 1: Check if source file exists
echo "📝 Test 1: Checking source files..."
if [ -f "bilateral_teleop_full_c.c" ]; then
    echo "   ✅ bilateral_teleop_full_c.c found"
    ((PASS++))
else
    echo "   ❌ bilateral_teleop_full_c.c NOT found"
    ((FAIL++))
fi

if [ -f "analyze_bilateral_logs.py" ]; then
    echo "   ✅ analyze_bilateral_logs.py found"
    ((PASS++))
else
    echo "   ❌ analyze_bilateral_logs.py NOT found"
    ((FAIL++))
fi

echo ""

# Test 2: Check GCC
echo "📝 Test 2: Checking GCC compiler..."
if command -v gcc &> /dev/null; then
    GCC_VERSION=$(gcc --version | head -n1)
    echo "   ✅ GCC found: $GCC_VERSION"
    ((PASS++))
else
    echo "   ❌ GCC NOT found"
    echo "      Install with: sudo apt-get install build-essential"
    ((FAIL++))
fi

echo ""

# Test 3: Check Python3
echo "📝 Test 3: Checking Python3..."
if command -v python3 &> /dev/null; then
    PYTHON_VERSION=$(python3 --version)
    echo "   ✅ Python3 found: $PYTHON_VERSION"
    ((PASS++))
else
    echo "   ❌ Python3 NOT found"
    ((FAIL++))
fi

echo ""

# Test 4: Check Python packages
echo "📝 Test 4: Checking Python packages..."
MISSING_PACKAGES=""

python3 -c "import pandas" 2>/dev/null
if [ $? -eq 0 ]; then
    echo "   ✅ pandas installed"
    ((PASS++))
else
    echo "   ⚠️  pandas NOT installed"
    MISSING_PACKAGES="$MISSING_PACKAGES pandas"
    ((FAIL++))
fi

python3 -c "import numpy" 2>/dev/null
if [ $? -eq 0 ]; then
    echo "   ✅ numpy installed"
    ((PASS++))
else
    echo "   ⚠️  numpy NOT installed"
    MISSING_PACKAGES="$MISSING_PACKAGES numpy"
    ((FAIL++))
fi

python3 -c "import matplotlib" 2>/dev/null
if [ $? -eq 0 ]; then
    echo "   ✅ matplotlib installed"
    ((PASS++))
else
    echo "   ⚠️  matplotlib NOT installed"
    MISSING_PACKAGES="$MISSING_PACKAGES matplotlib"
    ((FAIL++))
fi

if [ -n "$MISSING_PACKAGES" ]; then
    echo ""
    echo "   📦 Install missing packages with:"
    echo "      pip3 install$MISSING_PACKAGES"
fi

echo ""

# Test 5: Check wireless tools
echo "📝 Test 5: Checking wireless tools..."
if command -v iwconfig &> /dev/null; then
    echo "   ✅ iwconfig found"
    ((PASS++))
else
    echo "   ❌ iwconfig NOT found"
    echo "      Install with: sudo apt-get install wireless-tools"
    ((FAIL++))
fi

if command -v ifconfig &> /dev/null; then
    echo "   ✅ ifconfig found"
    ((PASS++))
else
    echo "   ❌ ifconfig NOT found"
    echo "      Install with: sudo apt-get install net-tools"
    ((FAIL++))
fi

echo ""

# Test 6: Try to compile
echo "📝 Test 6: Testing compilation..."
if [ -f "bilateral_teleop_full_c.c" ]; then
    # Capture both output and exit code properly
    COMPILE_OUTPUT=$(gcc -O3 -Wall -Wextra -std=c11 -o bilateral_teleop_full_c bilateral_teleop_full_c.c -lm -lpthread 2>&1)
    COMPILE_EXIT=$?
    
    # Show first 20 lines of output if there is any
    if [ -n "$COMPILE_OUTPUT" ]; then
        echo "$COMPILE_OUTPUT" | head -n 20
    fi
    
    if [ $COMPILE_EXIT -eq 0 ] && [ -f "bilateral_teleop_full_c" ]; then
        echo "   ✅ Compilation successful"
        ((PASS++))
        
        # Check binary size
        SIZE=$(ls -lh bilateral_teleop_full_c | awk '{print $5}')
        echo "   📊 Binary size: $SIZE"
    else
        echo "   ❌ Compilation failed (exit code: $COMPILE_EXIT)"
        ((FAIL++))
    fi
else
    echo "   ⚠️  Source file not found, skipping compilation test"
fi

echo ""

# Test 7: Check WiFi interface
echo "📝 Test 7: Checking WiFi interface..."
INTERFACE="wlp1s0"

if ip link show $INTERFACE &> /dev/null; then
    echo "   ✅ Interface $INTERFACE found"
    ((PASS++))
    
    # Check current mode (requires root)
    if [ "$EUID" -eq 0 ]; then
        MODE=$(iwconfig $INTERFACE 2>&1 | grep Mode: | awk -F: '{print $2}' | awk '{print $1}')
        echo "   📊 Current mode: $MODE"
        
        if [ "$MODE" = "Monitor" ]; then
            echo "   ✅ Already in monitor mode"
        else
            echo "   ℹ️  Currently in $MODE mode (will be switched to monitor mode when running)"
        fi
    else
        echo "   ℹ️  Run as root to check interface mode"
    fi
else
    echo "   ⚠️  Interface $INTERFACE NOT found"
    echo "      Available interfaces:"
    ip link show | grep -E "^[0-9]+:" | awk -F': ' '{print "      - " $2}'
    ((FAIL++))
fi

echo ""

# Summary
echo "========================================================================"
echo "Test Summary"
echo "========================================================================"
echo "✅ Passed: $PASS"
echo "❌ Failed: $FAIL"
echo ""

if [ $FAIL -eq 0 ]; then
    echo "🎉 All tests passed! System is ready."
    echo ""
    echo "📋 Next steps:"
    echo "   1. Run: sudo bash quickstart.sh"
    echo "   2. Or manually: sudo ./bilateral_teleop_full_c wlp1s0"
    echo "   3. Analyze: python3 analyze_bilateral_logs.py bilateral_log_*.csv"
    exit 0
else
    echo "⚠️  Some tests failed. Please fix the issues above."
    exit 1
fi
