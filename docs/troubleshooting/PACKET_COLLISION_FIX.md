## Packet Collision and Queueing Experiment (Linux)

This guide defines a reproducible experiment to test the hypothesis that
the central‑monitor architecture suffers from **correlated packet loss bursts**
primarily due to AP/PC medium‑access and queueing effects, rather than
only a single half‑duplex Wi‑Fi dongle.

The goal is to generate plots similar to the existing packet‑loss and
"bursts ≥2 per 1000 packets" figures, but now with additional Linux‑side
measurements (queue occupancy, airtime usage, etc.) to support the
collision/queueing explanation.

---

### 1. Test Setups

Use the same three logical configurations as in the main study:

1. **Direct ESP32 (ESP‑NOW)**  
	 - ESP32 master sends control commands directly to the ESP32 slave
		 using ESP‑NOW.  
	 - The Linux PC only logs results via serial or a low‑rate telemetry
		 channel that does **not** participate in the high‑rate control path.

2. **Central Monitor – Single NIC**  
	 - One Wi‑Fi NIC on Linux associated with the AP.  
	 - ESP32 board(s) communicate with the PC via UDP or TCP over Wi‑Fi.  
	 - PC relays commands and sensor data (bidirectional).

3. **Central Monitor – Dual NICs**  
	 - Two Wi‑Fi NICs on Linux, both associated with the **same** AP and
		 SSID.  
	 - One NIC is bound to the RX socket (ESP32 → PC), the other to the
		 TX socket (PC → ESP32), reproducing your "two dongle" test.

For each configuration, sweep the command rate over the same values used
in your existing benchmarks (e.g. 100, 200, 300, 400, 500 Hz).

---

### 2. Linux Tools to Enable

Run these tools on the Linux PC during each trial:

- `tcpdump` (or `tshark`) on the Wi‑Fi interface(s) to capture all
	packets between PC and ESP32/AP.  
	Example (replace `wlan0` with your interface):

	```bash
	sudo tcpdump -i wlan0 -w rtt_capture_wlan0.pcap host <esp32_ip> or host <ap_ip>
	```

- `iw` / `iwconfig` / `ethtool` to log link quality, bitrate, and retry
	statistics before and after each run.

- `/proc/net/` counters for queue and error statistics (e.g.
	`/proc/net/dev`). Capture snapshots at start and end of each test.

- Optional: `perf` or `pidstat` to confirm the CPU is not saturated.

All commands should be scripted into a simple shell script so that each
trial is repeatable (start capture → run benchmark → stop capture → save
logs).

---

### 3. Benchmark Procedure

For **each** configuration and command rate:

1. Start Wi‑Fi packet capture and system logging on Linux.
2. Run the existing control benchmark for a fixed number of packets
	 (e.g. 10 000 commands) using your current tools
	 (e.g. `capture_benchmark_data.py`).
3. Save the results into a clearly named file, e.g.  
	 `results_central_singleNIC_300Hz.txt`.
4. Stop the packet capture and store the `.pcap` with a matching name.
5. Record environmental notes (AP model, distance, obstacles, other
	 network traffic, etc.).

Try to keep the environment as constant as possible between runs.

---

### 4. Post‑Processing and Metrics

Use Python on Linux to compute the following metrics from your existing
result files and from the new `.pcap` traces:

1. **Packet‑loss fraction** (already implemented).  
2. **Burst statistics**:  
	 - Number of bursts with length ≥ 2 per 1000 packets.  
	 - Distribution of burst lengths (histogram).  
	 - Fraction of all lost packets that occur inside bursts ≥ 2.
3. **Inter‑arrival times** at the PC and/or ESP32 derived from
	 timestamps in the `.pcap` or application logs.  
	 - Plot CDF or histogram to show long gaps.
4. **MAC retry and error counters** extracted from the Wi‑Fi driver
	 (where available) before/after each run.

You can add a new Python script, for example
`graphical_representation/Unilateral_data/RTT/analyze_collision_linux.py`,
which:  
– Reads the existing benchmark text logs.  
– Reads timestamps from `.pcap` files (via `pyshark` or `scapy`).  
– Outputs CSV files and plots in the same style as the current figures.

---

### 5. Expected Signatures if the Hypothesis Is Correct

If AP/PC medium‑access and queueing effects dominate, we expect:

- **Central Monitor (single and dual NICs)**:  
	- Burst count and average burst length increase strongly with command
		rate.  
	- `.pcap` traces show periods where no successful data packets are
		received for several control intervals, often accompanied by many
		retransmissions and backoffs.  
	- RX and TX streams show correlated gaps: when the PC is delayed in
		sending, it is often also delayed in receiving.

- **Direct ESP32 (ESP‑NOW)**:  
	- Overall loss fraction may remain higher, but burst lengths stay
		shorter and less rate‑dependent.  
	- Inter‑arrival gaps rarely exceed a small multiple of the control
		period.  
	- Fewer long sequences of retransmissions are visible in the radio
		traces (if captured).

If the two central‑monitor variants (single vs dual NICs) look
statistically similar, but both differ sharply from ESP‑NOW, that
supports the claim that the **two‑hop Wi‑Fi path plus PC/driver
queueing**, not merely the half‑duplex limitation of one dongle, is
responsible for the long loss bursts.

---

### 6. Suggested Wording for Results Section

Once you have the new plots, you can summarize them as follows:

> Linux‑side packet captures and queueing statistics corroborate the
> burst‑loss analysis. Across all command rates, the central‑monitor
> configurations (single and dual NIC) exhibit frequent multi‑packet
> gaps, accompanied by extended MAC backoff and retransmission episodes
> observable at the AP–PC interface. The dual‑NIC configuration does
> not materially reduce these bursts, indicating that local
> half‑duplexing on a single dongle is not the primary bottleneck.
> Instead, the two‑hop Wi‑Fi path and associated queueing in the AP and
> host networking stack create congestion episodes in which several
> consecutive control packets miss their deadlines. In contrast, the
> ESP‑NOW direct link retains shorter and less rate‑dependent loss
> bursts, consistent with its single‑hop, embedded‑only MAC.

You can then reference this file from the main architecture comparison
document and include one or two representative figures.

