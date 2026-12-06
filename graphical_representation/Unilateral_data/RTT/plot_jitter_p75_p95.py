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

# Build series
jitter_pd = series_from_csv(CSV_PD, "Jitter (Std Dev) (μs)")
p75_pd = series_from_csv(CSV_PD, "P75 (μs)")
p95_pd = series_from_csv(CSV_PD, "P95 (μs)")

jitter_kal = series_from_csv(CSV_KAL, "Jitter (Std Dev) (μs)")
p75_kal = series_from_csv(CSV_KAL, "P75 (μs)")
p95_kal = series_from_csv(CSV_KAL, "P95 (μs)")

# Bilateral (Dual Dongle) data - hardcoded from dual_dongle_bilateral_results_avg.txt
jitter_mon = [5210.0, 3747.8, 2228.2, 2734.5, 1445.7]
p75_mon = [8734.2, 3772.2, 5126.5, 3523.2, 2768.0]
p95_mon = [16905.5,9922.4,7867.8,7376.5,5606.1]

# Colorblind-friendly colors
colors = {
    "pd": "#0072B2",   # blue
    "kal": "#D55E00",  # orange
    "mon": "#009E73",  # green
}

fig, axes = plt.subplots(1, 3, figsize=(13, 5), sharex=True)

# Jitter
ax = axes[0]
ax.plot(rates, jitter_pd, marker="o", color=colors["pd"], label="ESP32 Direct")
ax.plot(rates, jitter_kal, marker="s", color=colors["kal"], label="ESP32 Direct + EKF")
ax.plot(rates, jitter_mon, marker="^", color=colors["mon"], label="Central Monitor ")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("Jitter (std dev) [μs]")
ax.set_title("Jitter")
ax.grid(True, linestyle="--", alpha=0.5)

# P75
ax = axes[1]
ax.plot(rates, p75_pd, marker="o", color=colors["pd"], label="ESP32 Direct (No Control)")
ax.plot(rates, p75_kal, marker="s", color=colors["kal"], label="ESP32 Direct + EKF")
ax.plot(rates, p75_mon, marker="^", color=colors["mon"], label="Bilateral (Dual Dongle)")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("P75 latency [μs]")
ax.set_title("75th percentile")
ax.grid(True, linestyle="--", alpha=0.5)

# P95
ax = axes[2]
ax.plot(rates, p95_pd, marker="o", color=colors["pd"], label="ESP32 Direct (No Control)")
ax.plot(rates, p95_kal, marker="s", color=colors["kal"], label="ESP32 Direct + EKF")
ax.plot(rates, p95_mon, marker="^", color=colors["mon"], label="Bilateral (Dual Dongle)")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("P95 latency [μs]")
ax.set_title("95th percentile")
ax.grid(True, linestyle="--", alpha=0.5)

# Legend below all
handles, labels = axes[0].get_legend_handles_labels()
fig.legend(handles, labels, loc="lower center", ncol=3, bbox_to_anchor=(0.5, 0.02), frameon=True, fontsize=10)

fig.suptitle("Variability across architectures: Jitter, P75, P95", y=0.98, fontsize=13)
fig.tight_layout(rect=[0, 0.12, 1, 0.95])

fig.savefig("jitter_p75_p95.png", dpi=300)
plt.show()
