# How the Data Collection Works

## Simple Answer: YES, It's Automatic!

When you run `monitor_with_metrics.py`, it will **automatically**:
1. ✅ Capture all ESP32 packets
2. ✅ Control the motors (bilateral teleoperation)
3. ✅ Log all data in the background
4. ✅ Generate plots when you stop
5. ✅ Save everything to files

**You don't need to do anything special!**

---

## Step-by-Step: What Happens

### Step 1: You Start the Program

```bash
cd computer_monitor
python3 monitor_with_metrics.py
```

### Step 2: Program Asks You Questions

```
Experiment name: test1
Duration (seconds, 0=unlimited): 60
Enable data logging? (y/n): y
```

Just answer these!

### Step 3: You Move the Motors

- **The computer receives ESP32 packets** (position, velocity, torque)
- **The computer sends control commands** back to ESP32s
- **Everything is being logged automatically** in the background
- You just operate your motors normally!

### Step 4: After 60 Seconds (or you press Ctrl+C)

Program automatically:
```
💾 Saving experiment data...
   ✓ Saved statistics
   ✓ Saved time-series data
   
📈 Generating research plots...
   ✓ Saved analysis plots
   ✓ Saved latency CDF
   
✅ Experiment complete!
Data saved to: experiment_data/test1_20251120_123456/
```

### Step 5: Check Your Results

```bash
ls experiment_data/test1_*/
```

You'll see:
- `analysis_plots.png` ← Open this!
- `statistics.json` ← Read this!
- `timeseries.csv` ← Raw data
- Other files...

---

## How Does It Get Motor Data?

### The Computer is in "Monitor Mode"

```
ESP32 #1 ──────► Radio waves ──────► Computer (listening)
         ◄──────               ◄──────
         
ESP32 #2 ──────► Radio waves ──────► Computer (listening)
         ◄──────               ◄──────
```

**The computer is like a WiFi "sniffer":**
- It listens to all ESP-NOW packets in the air
- It captures motor position, velocity, torque from ESP32s
- It sends control commands back
- All of this is logged automatically!

---

## What You Actually Need to Do

### Before Running:

1. **Flash ESP32s with firmware**
   ```bash
   cd esp_firmware
   pio run -t upload  # Upload to Motor 1
   pio run -t upload  # Upload to Motor 2
   ```

2. **Put computer WiFi in monitor mode**
   ```bash
   cd computer_monitor
   sudo ./prep.sh
   ```

### During Experiment:

1. **Start the program**
   ```bash
   python3 monitor_with_metrics.py
   ```

2. **Answer the questions**
   - Experiment name: anything you want
   - Duration: how long to record (60 = 1 minute)
   - Enable logging: **y** (yes!)

3. **Move your motors!**
   - Twist Motor 1
   - Motor 2 should follow
   - Computer is logging everything!

4. **Wait for it to finish** (or press Ctrl+C when done)

5. **Check your data**
   ```bash
   cd experiment_data
   ls
   # Open the PNG files to see your results!
   ```

---

## The Data Flow

```
┌─────────────────────────────────────────────────────┐
│ ESP32 Motor 1                                       │
│ - Reads encoder: position, velocity                │
│ - Applies torque command                            │
│ - Sends packet via ESP-NOW every 50ms               │
└──────────────┬──────────────────────────────────────┘
               │
               │ ESP-NOW packet (wireless)
               ▼
┌─────────────────────────────────────────────────────┐
│ Computer (Linux in Monitor Mode)                    │
│                                                     │
│ monitor_with_metrics.py captures packet:           │
│   ├─ Timestamp                                      │
│   ├─ Motor 1 position = 0.523 rad                  │
│   ├─ Motor 1 velocity = 12.4 rad/s                 │
│   └─ Motor 1 torque = 0.8 N⋅m                      │
│                                                     │
│ research_data_logger.py logs it:                   │
│   ├─ Adds to timeseries                            │
│   ├─ Computes latency                              │
│   └─ Checks for saturation                         │
│                                                     │
│ Computer calculates control:                       │
│   torque = Kp*(pos2-pos1) + Kd*(vel2-vel1)        │
│                                                     │
│ Computer sends command back                         │
└──────────────┬──────────────────────────────────────┘
               │
               │ Control command (wireless)
               ▼
┌─────────────────────────────────────────────────────┐
│ ESP32 Motor 2                                       │
│ - Receives torque command                           │
│ - Applies torque to motor                           │
│ - Sends its own status packet                       │
└─────────────────────────────────────────────────────┘
```

**All of this happens automatically. You just run the program and move the motors!**

---

## What Gets Logged?

### Every 10ms (100 Hz):
- Motor 1 position, velocity, torque
- Motor 2 position, velocity, torque
- Position error (difference between motors)
- Velocity error
- Control torque command
- Timestamp

### Special Events:
- When packets arrive (for latency calculation)
- When velocity > 40 rad/s (saturation warning)
- When packets are lost

---

## The Output Files Explained

After your experiment, you get a folder like:
```
experiment_data/test1_20251120_123456/
```

### Files You'll Use:

**1. `analysis_plots.png`** - Main figure (8 subplots)
- Latency histogram
- Packet jitter
- Position error CDF
- Position tracking over time
- Velocity over time
- Torque distribution
- Position error over time
- Summary statistics box

**Use this in your report!**

**2. `statistics.json`** - All the numbers
```json
{
  "latency": {
    "mean_us": 450,
    "p95_us": 850,
    ...
  },
  "position_tracking": {
    "rms_error_rad": 0.034,
    ...
  }
}
```

**Use these numbers in your tables!**

**3. `timeseries.csv`** - Raw data
```
timestamp_us, motor1_pos, motor1_vel, ...
0, 0.0, 0.0, ...
10000, 0.023, 1.2, ...
...
```

**Use this if you want custom analysis in MATLAB/Python**

---

## Common Questions

### Q: Do I need to write any code?
**A:** No! Just run `monitor_with_metrics.py` and answer the questions.

### Q: How does the computer get the motor data?
**A:** It listens to ESP-NOW packets in the air (like a WiFi sniffer).

### Q: Does it log automatically?
**A:** YES! When you say "y" to enable logging, it logs everything automatically.

### Q: When do the plots get generated?
**A:** When the experiment ends (after duration expires or you press Ctrl+C).

### Q: What if I just want to test without logging?
**A:** Answer "n" when asked "Enable data logging?". It will run normally but won't save anything.

### Q: Can I run multiple experiments?
**A:** Yes! Each experiment gets its own timestamped folder.

---

## Example Session

```bash
$ cd computer_monitor
$ python3 monitor_with_metrics.py

Experiment name: first_test
Duration (seconds, 0=unlimited): 30
Enable data logging? (y/n): y

📊 Research Data Logger Initialized
   Experiment ID: first_test_20251120_145623
   Max samples: 3600
   Output directory: ./experiment_data

🚀 Experiment started at t=0

[You see packets being received...]
Motor 1: pos=0.123 vel=5.4 torque=0.8
Motor 2: pos=0.119 vel=5.2 torque=-0.8

[After 30 seconds...]

💾 Saving experiment data to ./experiment_data/first_test_20251120_145623
   ✓ Saved 3000 time-series samples
   ✓ Saved 600 RTT measurements
   ✓ Saved statistics

📈 Generating research plots...
   ✓ Saved analysis plots to analysis_plots.png
   ✓ Saved latency CDF plot

✅ Experiment complete!

$ cd experiment_data/first_test_20251120_145623
$ ls
analysis_plots.png  latency_cdf.png  statistics.json  timeseries.csv  ...

$ # Open the plot!
$ xdg-open analysis_plots.png
```

---

## Summary

**YOU:** Run program, move motors
**COMPUTER:** Captures everything, logs everything, plots everything
**YOU:** Check the results folder when done

**It's that simple!** 🎉

The data collection is **fully automatic** once you start the program with logging enabled.
