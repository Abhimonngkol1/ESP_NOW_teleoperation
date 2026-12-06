# Communication Benchmark Instructions

This guide explains how to run the communication benchmarks for your research paper.

## Hardware Setup

1. **Two ESP32 boards** (ESP32 WROOM-32 or similar)
2. Connect both to your computer via USB
3. Note the COM ports for each ESP32

## Step 1: Upload Benchmark Code

### Upload to Motor 1 (First ESP32)
1. Open `platformio.ini` and set:
   ```ini
   upload_port = COM3  ; Your first ESP32 port
   ```

2. In `src/communication_benchmark.cpp`, verify:
   ```cpp
   #define MOTOR_ID 1
   ```

3. Upload:
   ```bash
   pio run --target upload
   ```

### Upload to Motor 2 (Second ESP32)
1. Open `platformio.ini` and change:
   ```ini
   upload_port = COM4  ; Your second ESP32 port
   ```

2. In `src/communication_benchmark.cpp`, change:
   ```cpp
   #define MOTOR_ID 2
   ```

3. Upload:
   ```bash
   pio run --target upload
   ```

## Step 2: Run Benchmark Test

1. **Open Serial Monitors** for both ESP32s (115200 baud)
   - PlatformIO: `pio device monitor --port COM3`
   - Arduino IDE: Tools → Serial Monitor

2. **Start the test** by pressing `s` in EITHER serial monitor
   - Both ESP32s will automatically start testing
   - Tests run for 30 seconds at each frequency
   - Total test time: ~2.5 minutes (5 frequencies × 30 sec)

3. **Monitor progress**:
   ```
   [100 Hz] Progress: 15/30 sec | Sent: 1500 | Received: 1495 | Lost: 5
   ```

4. **Save the results**:
   - When complete, you'll see "ALL TESTS COMPLETED!"
   - Copy ALL text between these markers:
     ```
     --- CSV DATA START ---
     [CSV data here]
     --- CSV DATA END ---
     ```
   - Save to a file: `results_motor1.txt`
   - Repeat for Motor 2: `results_motor2.txt`

## Step 3: Analyze Results

### Install Python Dependencies
```bash
pip install pandas numpy matplotlib seaborn
```

### Run Analysis Script
```bash
python analyze_communication_benchmark.py results_motor1.txt
```

This generates:
- `Fig1_RTT_distribution_vs_rate.png` - Violin/box plot for Section 4.1.1
- `Fig2_Packet_loss_vs_rate.png` - Bar chart for Section 4.1.2
- `Table1_RTT_statistics.csv` - Mean, Std Dev, Percentiles
- `Table2_Burst_loss_statistics.csv` - Burst loss breakdown
- `Summary_Report.txt` - Text summary of findings

## Expected Results

### At 100 Hz:
- RTT: ~300-500 μs (mean)
- Packet Loss: <0.1%
- Very low burst losses

### At 1000 Hz:
- RTT: ~500-2000 μs (higher variance)
- Packet Loss: 1-5%
- More burst losses (2-3 consecutive packets)

## Troubleshooting

### No packets received:
- Check both ESP32s are on WiFi Channel 1
- Verify MAC addresses are being printed
- Restart both ESP32s and try again

### High packet loss at all frequencies:
- Reduce distance between ESP32s (<5 meters)
- Check for WiFi interference (move away from routers)
- Verify both ESP32s are running at 54 Mbps

### Analysis script errors:
- Ensure you copied the ENTIRE output including RTT samples
- Check CSV format is correct (comma-separated)
- Look for lines starting with `rtt_samples_100Hz:`

## Testing Multiple Architectures

For testing 3 different architectures (e.g., basic, optimized, TDMA):

1. **Architecture 1**: Run benchmark with `simulator_motor.cpp`
2. Save results as `results_arch1_motor1.txt`
3. **Architecture 2**: Modify code (e.g., add AMPDU disable), re-upload
4. Save results as `results_arch2_motor1.txt`
5. **Architecture 3**: Modify further (e.g., add TDMA timing)
6. Save results as `results_arch3_motor1.txt`

Then analyze each:
```bash
python analyze_communication_benchmark.py results_arch1_motor1.txt
python analyze_communication_benchmark.py results_arch2_motor1.txt
python analyze_communication_benchmark.py results_arch3_motor1.txt
```

Compare the generated figures side-by-side in your paper.

## Paper Integration

### Section 4.1.1 (RTT Distribution)
- Insert `Fig1_RTT_distribution_vs_rate.png`
- Reference `Table1_RTT_statistics.csv` for specific values
- Text: "As shown in Figure 1, RTT increases with transmission rate..."

### Section 4.1.2 (Packet Loss)
- Insert `Fig2_Packet_loss_vs_rate.png`
- Reference `Table2_Burst_loss_statistics.csv` for burst analysis
- Text: "Figure 2 demonstrates that packet loss remains below 0.5% at frequencies up to 500 Hz..."

### LaTeX Example:
```latex
\begin{figure}[ht]
    \centering
    \includegraphics[width=0.8\textwidth]{Fig1_RTT_distribution_vs_rate.png}
    \caption{RTT distribution across different transmission rates. 
             Violin plots show the full distribution, with box plots 
             indicating median and quartiles.}
    \label{fig:rtt_distribution}
\end{figure}
```

## Notes

- Each test runs for 30 seconds to ensure statistical significance
- RTT buffer stores 1000 samples for distribution analysis
- Burst loss detection tracks consecutive packet gaps (2, 3, 4, 5+)
- All timestamps use microsecond precision for accurate RTT measurement

Good luck with your research paper!
