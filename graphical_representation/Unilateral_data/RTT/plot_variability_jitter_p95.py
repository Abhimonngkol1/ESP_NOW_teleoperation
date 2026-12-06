import matplotlib.pyplot as plt
import pandas as pd
from pathlib import Path

BASE = Path(__file__).parent

# Source CSVs
CSV_PD = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Table1_RTT_statistics.csv"
CSV_KAL = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Table1_Control_Loop_statistics.csv"
CSV_MON = BASE / "MON_DATA" / "Table1_Control_Loop_statistics.csv"

rates = [100, 200, 300, 400, 500]

def series_from_csv(path: Path, col: str):
    df = pd.read_csv(path)
    return [float(df[df["Frequency (Hz)"] == r][col].iloc[0]) for r in rates]

# Build series for jitter, p75, p95
jitter_pd = series_from_csv(CSV_PD, "Jitter (Std Dev) (μs)")
p75_pd = series_from_csv(CSV_PD, "P75 (μs)")
p95_pd = series_from_csv(CSV_PD, "P95 (μs)")

jitter_kal = series_from_csv(CSV_KAL, "Jitter (Std Dev) (μs)")
p75_kal = series_from_csv(CSV_KAL, "P75 (μs)")
p95_kal = series_from_csv(CSV_KAL, "P95 (μs)")

jitter_mon = series_from_csv(CSV_MON, "Jitter (Std Dev) (μs)")
p75_mon = series_from_csv(CSV_MON, "P75 (μs)")
p95_mon = series_from_csv(CSV_MON, "P95 (μs)")

# Colorblind-friendly colors
colors = {
    "pd": "#0072B2",   # blue
    "kal": "#D55E00",  # orange
    "mon": "#009E73",  # green
}

fig, axes = plt.subplots(1, 2, figsize=(11.5, 4.8), sharex=True)

# Jitter (std dev)
ax = axes[0]
ax.plot(rates, jitter_pd, marker="o", color=colors["pd"], label="ESP32 PD (RTT)")
ax.plot(rates, jitter_kal, marker="s", color=colors["kal"], label="ESP32 + EKF (control loop)")
ax.plot(rates, jitter_mon, marker="^", color=colors["mon"], label="Monitored teleop (control loop)")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("Jitter (std dev) [μs]")
ax.set_title("Jitter")
ax.grid(True, linestyle="--", alpha=0.5)

# Percentiles: overlay P75 and P95
ax = axes[1]
ax.plot(rates, p95_pd, marker="o", color=colors["pd"], label="PD P95")
ax.plot(rates, p75_pd, marker="o", linestyle="--", color=colors["pd"], label="PD P75")
ax.plot(rates, p95_kal, marker="s", color=colors["kal"], label="EKF P95")
ax.plot(rates, p75_kal, marker="s", linestyle="--", color=colors["kal"], label="EKF P75")
ax.plot(rates, p95_mon, marker="^", color=colors["mon"], label="Mon P95")
ax.plot(rates, p75_mon, marker="^", linestyle="--", color=colors["mon"], label="Mon P75")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("Latency percentiles [μs]")
ax.set_title("Percentiles (P75 & P95)")
ax.grid(True, linestyle="--", alpha=0.5)

# Combined legend below
handles, labels = axes[0].get_legend_handles_labels()
handles2, labels2 = axes[1].get_legend_handles_labels()
handles += handles2
labels += labels2
fig.legend(handles, labels, loc="lower center", ncol=3, bbox_to_anchor=(0.5, -0.12), frameon=True, fontsize=10)

fig.suptitle("Variability: jitter with P75 & P95 across architectures", y=1.02, fontsize=13)
fig.tight_layout(rect=[0, 0.12, 1, 1])

fig.savefig("variability_jitter_p75_p95.png", dpi=300)
plt.show()
