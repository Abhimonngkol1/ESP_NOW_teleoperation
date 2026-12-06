import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

BASE = Path(__file__).parent

# Paths to the three CSVs
csv_nokal = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Table2_Burst_loss_statistics.csv"
csv_kal = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Table2_Burst_loss_statistics.csv"
csv_mon = BASE / "MON_DATA" / "Table2_Burst_loss_statistics.csv"

# Load data
nokal = pd.read_csv(csv_nokal)
kal = pd.read_csv(csv_kal)
mon = pd.read_csv(csv_mon)

rates = nokal["Frequency (Hz)"].tolist()
labels = [str(r) for r in rates]

# We will compare the count of 2+ burst losses per frequency
# by summing Burst-2, Burst-3, Burst-4, Burst-5+

def total_bursts(df):
    return (
        df["Burst-2 (pairs)"]
        + df["Burst-3 (triplets)"]
        + df["Burst-4 (quads)"]
        + df["Burst-5+ (5+)"]
    ).tolist()

bursts_nokal = total_bursts(nokal)
bursts_kal = total_bursts(kal)
bursts_mon = total_bursts(mon)

x = range(len(rates))
width = 0.25

plt.figure(figsize=(8, 4))

plt.bar([i - width for i in x], bursts_nokal, width=width, label="ESP32 no Kalman (TEST1)")
plt.bar(x, bursts_kal, width=width, label="ESP32 with EKF (TEST4)")
plt.bar([i + width for i in x], bursts_mon, width=width, label="Monitored system (MON_DATA)")

plt.xticks(x, labels)
plt.xlabel("Command Rate [Hz]")
plt.ylabel("Number of burst-loss events (\u22652 packets)")
plt.title("Burst Packet Loss Events vs Command Rate")
plt.legend()
plt.grid(axis="y", linestyle="--", alpha=0.5)
plt.tight_layout()

plt.savefig("burst_loss_combined.png", dpi=300)
plt.show()
