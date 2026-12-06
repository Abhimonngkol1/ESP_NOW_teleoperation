# ✅ Comparison Script Updated - Summary

**Date:** December 11, 2025  
**Issue:** Limited USB ports - cannot run both motor ESP32s and gateway ESP32 simultaneously  
**Solution:** Modified comparison script to support step-by-step testing

---

## 🎯 What Changed

The `compare_architectures.sh` script now supports **4 modes**:

### Mode 1: Both Tests (Original - if you have enough USB ports)
```bash
sudo ./compare_architectures.sh wlp1s0 /dev/ttyUSB1
```
Runs raw socket test, then gateway test, then comparison.

### Mode 2: Raw Socket Only ⭐ NEW
```bash
sudo ./compare_architectures.sh rawsocket wlp1s0
```
- Runs only the raw socket test
- Saves results to `/tmp/raw_socket_test.log`
- Tells you what to do next

### Mode 3: Gateway Only ⭐ NEW
```bash
sudo ./compare_architectures.sh gateway /dev/ttyUSB1
```
- Runs only the gateway test
- Saves results to `/tmp/gateway_test.log`
- Tells you what to do next

### Mode 4: Compare Previous Results ⭐ NEW
```bash
sudo ./compare_architectures.sh compare
```
- Loads results from previous tests
- Generates comparison table
- Provides analysis and recommendation

---

## 🚀 Recommended Workflow (Limited USB Ports)

### Step 1: Run Raw Socket Test
```bash
# Connect: Both motor ESP32s via USB
sudo ./compare_architectures.sh rawsocket wlp1s0

# Output:
✅ Raw Socket Test Complete!
📁 Results saved to: /tmp/raw_socket_test.log

📝 Next steps:
   1. Disconnect motor ESP32s from USB
   2. Flash gateway firmware to spare ESP32
   3. Connect gateway ESP32 via USB
   4. Connect motor ESP32s to power (no USB needed)
   5. Run: sudo ./compare_architectures.sh gateway /dev/ttyUSB1
   6. Then run: sudo ./compare_architectures.sh compare
```

### Step 2: Change Hardware Setup
```
❌ Disconnect motor ESP32s from USB
✅ Flash gateway firmware to spare ESP32
✅ Connect gateway ESP32 via USB
✅ Power motor ESP32s (external power or battery)
```

### Step 3: Run Gateway Test
```bash
# Connect: Gateway ESP32 via USB, motors powered externally
sudo ./compare_architectures.sh gateway /dev/ttyUSB1

# Output:
✅ Gateway Test Complete!
📁 Results saved to: /tmp/gateway_test.log

📝 Next step:
   Run comparison: sudo ./compare_architectures.sh compare
```

### Step 4: Compare Results
```bash
sudo ./compare_architectures.sh compare

# Output:
======================================================================
COMPARISON SUMMARY
======================================================================

Metric                    | Raw Socket           | Gateway
------------------------------------------------------------------------
Total Packets             | 15000                | 15200
Motor 1 Loss Rate         | 10.00%               | 1.30%
Motor 2 Loss Rate         | 9.80%                | 1.25%
Parse Errors              | 0                    | 0
Avg RTT (ms)              | 5.23                 | 3.45
Position Error (rad)      | 0.0123               | 0.0098
Velocity Error (rad/s)    | 0.0045               | 0.0032
======================================================================

ANALYSIS:
✅ Gateway has 87.0% lower packet loss than raw socket!
   Recommendation: Use gateway architecture for production.
```

---

## 📝 Script Features

### Intelligent Mode Detection
- Automatically detects which mode to run based on arguments
- Clear error messages if wrong arguments provided
- Shows next steps after each test

### Progress Indicators
- Shows countdown before tests start
- Displays "⏱️ Test will run for 60 seconds" message
- Shows "✅ Test Complete!" when finished

### Hardware Setup Prompts
- Prompts you to confirm hardware is ready before starting
- Lists what connections are needed
- Allows Ctrl+C to cancel if not ready

### Results Persistence
- Results saved to `/tmp/` so they persist between tests
- Can run tests days apart and still compare
- Can re-run comparison without re-running tests

### Error Handling
- Checks if log files exist before comparing
- Provides clear error messages
- Tells you exactly what to run if files are missing

---

## 🔧 Technical Changes Made

### 1. Added Mode Detection
```bash
if [ "$#" -eq 1 ]; then
    if [ "$1" == "compare" ]; then
        MODE="compare"
    ...
elif [ "$#" -eq 2 ]; then
    if [ "$1" == "rawsocket" ]; then
        MODE="rawsocket"
        WIFI_INTERFACE=$2
    elif [ "$1" == "gateway" ]; then
        MODE="gateway"
        SERIAL_DEVICE=$2
    else
        MODE="both"
        ...
```

### 2. Wrapped Tests in Mode Checks
```bash
if [ "$MODE" == "rawsocket" ] || [ "$MODE" == "both" ]; then
    # Run raw socket test
    ...
    if [ "$MODE" == "rawsocket" ]; then
        # Show next steps and exit
        exit 0
    fi
fi
```

### 3. Added Compare-Only Mode
```bash
if [ "$MODE" == "compare" ] || [ "$MODE" == "both" ]; then
    if [ "$MODE" == "compare" ]; then
        # Load results from log files
        if [ ! -f "/tmp/raw_socket_test.log" ]; then
            echo "❌ ERROR: Raw socket results not found"
            exit 1
        fi
        # Extract and compare
    fi
fi
```

### 4. Enhanced User Guidance
```bash
echo "📝 NOTE: Make sure your ESP32 motors are powered and transmitting!"
echo "         Both motor ESP32s should be connected via USB."
echo ""
read -p "Press ENTER when ESP32 motors are ready (or Ctrl+C to skip)..."
```

---

## 🎯 Benefits

### For Users with Limited USB Ports ⭐
- Can run tests one at a time
- No need to disconnect/reconnect during test
- Clear instructions on hardware setup changes

### For All Users
- More flexible testing
- Can re-run individual tests without affecting others
- Can compare old results without re-testing
- Better error messages
- Progress indicators

### For Debugging
- Can inspect log files between tests
- Can verify one architecture before testing the other
- Can run tests at different times

---

## 📊 Current System State

### Files Modified:
- ✅ `compare_architectures.sh` - Enhanced with 4 modes

### Files Created:
- ✅ `FLEXIBLE_COMPARISON_GUIDE.md` - Step-by-step guide
- ✅ `COMPARISON_SCRIPT_UPDATE.md` - This summary

### Programs Compiled:
- ✅ `bilateral_teleop_full_c` - Raw socket implementation
- ✅ `bilateral_teleop_gateway` - Gateway implementation (with corrected packet loss calculation)

### Fixes Applied:
- ✅ Gateway packet loss calculation now uses +1 increment (not +256)
- ✅ Serial device updated to /dev/ttyUSB1 (correct device)

---

## 🚀 Ready to Test!

You can now start testing with:

```bash
# Step 1: Raw socket test (motors via USB)
sudo ./compare_architectures.sh rawsocket wlp1s0

# Step 2: Change hardware setup (see prompts)

# Step 3: Gateway test (gateway via USB, motors powered externally)
sudo ./compare_architectures.sh gateway /dev/ttyUSB1

# Step 4: Compare results
sudo ./compare_architectures.sh compare
```

---

**Status:** ✅ Ready for step-by-step testing  
**Time per test:** 60 seconds  
**Total time:** ~5 minutes (with hardware changes)

**Created:** December 11, 2025
