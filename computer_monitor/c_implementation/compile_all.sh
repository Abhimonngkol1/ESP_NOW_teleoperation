#!/bin/bash
# Quick compilation script for all diagnostic tools

echo "Compiling ESP-NOW diagnostic tools..."
echo ""

cd "$(dirname "$0")"

# Function to compile with proper flags
compile() {
    local name=$1
    local source=$2
    echo "Compiling $name..."
    gcc -D_POSIX_C_SOURCE=199309L -D_GNU_SOURCE -O3 -Wall -std=c11 \
        -o "$name" "$source" -lm -lpthread
    if [ $? -eq 0 ]; then
        echo "  ✓ $name compiled successfully"
        return 0
    else
        echo "  ✗ $name compilation failed"
        return 1
    fi
}

# Compile all tools
SUCCESS=0
FAILED=0

if compile "linuxespnow_receive_enhanced" "linuxespnow_receive_enhanced.c"; then
    ((SUCCESS++))
else
    ((FAILED++))
fi

if compile "espnow_receiver" "espnow_receiver.c"; then
    ((SUCCESS++))
else
    ((FAILED++))
fi

if compile "bilateral_teleop_full_c" "bilateral_teleop_full_c.c"; then
    ((SUCCESS++))
else
    ((FAILED++))
fi

echo ""
echo "=========================================="
echo "Compilation Summary"
echo "=========================================="
echo "Success: $SUCCESS"
echo "Failed:  $FAILED"
echo ""

if [ $FAILED -eq 0 ]; then
    echo "✓ All tools compiled successfully!"
    echo ""
    echo "You can now run:"
    echo "  sudo ./test_packet_reception.sh wlp1s0"
    echo ""
    echo "Or manually test each:"
    echo "  sudo ./linuxespnow_receive_enhanced wlp1s0"
    echo "  sudo ./espnow_receiver wlp1s0"
    echo "  sudo ./bilateral_teleop_full_c wlp1s0"
else
    echo "⚠ Some compilations failed. Check errors above."
fi

echo ""
