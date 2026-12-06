#!/bin/bash
# 🔍 Test ESP-NOW Packet Unpacking with Diagnostic Output
# This script tests the FIXED espnow_receiver to verify correct struct unpacking

set -e  # Exit on error

INTERFACE=${1:-wlp1s0}
TEST_DURATION=${2:-10}  # seconds

echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║   ESP-NOW Packet Unpacking Diagnostic Test                   ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "Interface: $INTERFACE"
echo "Duration:  ${TEST_DURATION}s"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then
  echo "❌ Please run as root (sudo)"
  exit 1
fi

# Check if interface exists
if ! ip link show "$INTERFACE" &> /dev/null; then
  echo "❌ Interface $INTERFACE not found!"
  echo "Available interfaces:"
  ip link show | grep -E "^[0-9]+" | awk '{print "  - " $2}' | sed 's/:$//'
  exit 1
fi

echo "✓ Running as root"
echo "✓ Interface $INTERFACE exists"
echo ""

# Verify monitor mode is already set
echo "📡 Verifying WiFi interface is in monitor mode..."
MODE=$(iwconfig "$INTERFACE" 2>/dev/null | grep -oP 'Mode:\K\w+' || echo "unknown")
CHANNEL=$(iwconfig "$INTERFACE" 2>/dev/null | grep -oP 'Channel:\K\d+' || echo "?")

if [ "$MODE" != "Monitor" ]; then
  echo "❌ Interface is not in monitor mode!"
  echo ""
  echo "Please run the setup script first:"
  echo "  cd /mnt/hgfs/bilateral_teleop"
  echo "  sudo ./prep.sh $INTERFACE"
  echo ""
  exit 1
fi

echo "  Mode:    $MODE ✓"
echo "  Channel: $CHANNEL"

if [ "$MODE" != "Monitor" ]; then
  echo "❌ Failed to set monitor mode!"
  exit 1
fi

echo "✓ Monitor mode configured"
echo ""

# Check if espnow_receiver exists
if [ ! -f "./espnow_receiver" ]; then
  echo "❌ espnow_receiver not found!"
  echo "Please compile first: gcc -o espnow_receiver espnow_receiver.c -O3 -Wall -lm"
  exit 1
fi

echo "✓ espnow_receiver compiled and ready"
echo ""

echo "════════════════════════════════════════════════════════════════"
echo "  INSTRUCTIONS FOR ANALYZING OUTPUT"
echo "════════════════════════════════════════════════════════════════"
echo ""
echo "The first 5 packets will show:"
echo "  1. RAW HEX DUMP of the 24-byte payload"
echo "  2. DECODED FIELDS with actual values"
echo ""
echo "Check for these signs of CORRECT unpacking:"
echo "  ✓ Motor ID should be 1 or 2 (not random values)"
echo "  ✓ Sequence numbers should increment: 0, 1, 2, 3..."
echo "  ✓ Timestamp should increase steadily"
echo "  ✓ Position should be in range [0, 2π] ≈ [0, 6.28]"
echo "  ✓ Velocity should be reasonable (< 50 rad/s typically)"
echo "  ✓ Torque should be reasonable (< 5 N⋅m typically)"
echo ""
echo "Signs of INCORRECT unpacking:"
echo "  ❌ Motor ID is garbage (255, random values)"
echo "  ❌ Position is huge (> 100) or NaN"
echo "  ❌ Values don't make physical sense"
echo ""
echo "════════════════════════════════════════════════════════════════"
echo ""
echo "Make sure your ESP32 is:"
echo "  1. Powered on and running firmware"
echo "  2. Broadcasting on WiFi channel 1"
echo "  3. Sending MotorState packets via ESP-NOW"
echo ""
echo "════════════════════════════════════════════════════════════════"
echo ""
echo "Starting receiver for ${TEST_DURATION} seconds..."
echo "Press Ctrl+C to stop early"
echo ""
echo "════════════════════════════════════════════════════════════════"
echo ""

# Run receiver with timeout
timeout "${TEST_DURATION}s" ./espnow_receiver "$INTERFACE" || true

echo ""
echo "════════════════════════════════════════════════════════════════"
echo "  TEST COMPLETE"
echo "════════════════════════════════════════════════════════════════"
echo ""
echo "If you saw:"
echo "  ✓ Motor IDs = 1 or 2"
echo "  ✓ Incrementing sequence numbers"
echo "  ✓ Reasonable position/velocity/torque values"
echo ""
echo "Then: ✅ UNPACKING IS NOW CORRECT!"
echo ""
echo "If you saw garbage values:"
echo "  ❌ Check ESP32 is sending correct struct format"
echo "  ❌ Run Wireshark to inspect raw packets"
echo "  ❌ Verify ESP32 struct matches: '<BxHxxxxIfff>' (24 bytes)"
echo ""
echo "════════════════════════════════════════════════════════════════"
