import matplotlib.pyplot as plt

# Command rates

rates = [100, 200, 300, 400, 500]

# ESP32_NOKAL_TEST1 (RTT baseline)
mean_nokal = [3912.8, 3880.5, 2287.2, 2200.3, 2065.3]
jitter_nokal = [655.0, 705.1, 713.0, 726.6, 548.0]
p95_nokal = [5097.4, 5096.3, 3636.3, 3698.1, 3348.1]

# ESP32_KAL_TEST4 (teleop with EKF)
mean_kal = [8825.4, 4303.5, 3799.8, 3317.6, 3028.8]
jitter_kal = [3806.8, 2650.5, 2147.3, 2261.1, 1470.4]
p95_kal = [17288.3, 9717.5, 9007.0, 6866.6, 6223.0]

# MON_DATA (monitored teleop)
mean_mon = [6965.5, 3645.3, 3501.4, 2636.9, 2545.4]
jitter_mon = [5210.0, 3747.8, 2228.2, 2734.5, 1445.7]
p95_mon = [16905.5,9922.4,7867.8,7376.5,5606.1]

# Colorblind-friendly colors
colors = {
	"nokal": "#0072B2",   # blue
	"kal": "#D55E00",     # orange
	"mon": "#009E73",     # green
}

fig, axes = plt.subplots(1, 3, figsize=(13, 5.5), sharex=True)

# Mean latency / RTT
ax = axes[0]
ax.plot(rates, mean_nokal, marker="o", color=colors["nokal"], label="ESP32 Direct")
ax.plot(rates, mean_kal, marker="s", color=colors["kal"], label="ESP32 Direct + EKF")
ax.plot(rates, mean_mon, marker="^", color=colors["mon"], label="Central Monitor")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("Mean latency / RTT [μs]")
ax.set_title("Mean latency")
ax.grid(True, linestyle="--", alpha=0.5)

# Jitter (std dev)
ax = axes[1]
ax.plot(rates, jitter_nokal, marker="o", color=colors["nokal"], label="ESP32 Direct")
ax.plot(rates, jitter_kal, marker="s", color=colors["kal"], label="ESP32 Direct + EKF")
ax.plot(rates, jitter_mon, marker="^", color=colors["mon"], label="Central Monitor")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("Jitter (std dev) [μs]")
ax.set_title("Jitter")
ax.grid(True, linestyle="--", alpha=0.5)

# P95 latency / RTT
ax = axes[2]
ax.plot(rates, p95_nokal, marker="o", color=colors["nokal"], label="ESP32 Direct")
ax.plot(rates, p95_kal, marker="s", color=colors["kal"], label="ESP32 Direct + EKF")
ax.plot(rates, p95_mon, marker="^", color=colors["mon"], label="Central Monitor")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("P95 latency / RTT [μs]")
ax.set_title("95th percentile")
ax.grid(True, linestyle="--", alpha=0.5)

# Single legend below all plots for clarity
handles, labels = axes[0].get_legend_handles_labels()
fig.legend(handles, labels, loc="lower center", ncol=3, bbox_to_anchor=(0.5, 0.02), frameon=True, fontsize=10)

fig.suptitle("Latency comparison across architectures\nBlue: ESP32 Direct, Orange: ESP32 Direct + EKF, Green: Central Monitor", y=0.98, fontsize=13)
fig.tight_layout(rect=[0, 0.12, 1, 0.95])

fig.savefig("latency_combined.png", dpi=300)
plt.show()
