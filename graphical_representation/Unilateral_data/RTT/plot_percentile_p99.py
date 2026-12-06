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

p99_pd = series_from_csv(CSV_PD, "P99 (μs)")
p99_kal = series_from_csv(CSV_KAL, "P99 (μs)")
p99_mon = series_from_csv(CSV_MON, "P99 (μs)")

colors = {
    "pd": "#0072B2",   # blue
    "kal": "#D55E00",  # orange
    "mon": "#009E73",  # green
}

fig, ax = plt.subplots(1, 1, figsize=(6.5, 4.5))

ax.plot(rates, p99_pd, marker="o", color=colors["pd"], label="ESP32 PD (RTT)")
ax.plot(rates, p99_kal, marker="s", color=colors["kal"], label="ESP32 + EKF (control loop)")
ax.plot(rates, p99_mon, marker="^", color=colors["mon"], label="Monitored teleop (control loop)")

ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("P99 latency [μs]")
ax.set_title("99th percentile latency across architectures")
ax.grid(True, linestyle="--", alpha=0.5)
ax.legend(loc="best", frameon=True)

fig.tight_layout()
fig.savefig("percentile_p99.png", dpi=300)
plt.show()
