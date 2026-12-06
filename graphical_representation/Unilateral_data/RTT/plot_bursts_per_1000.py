import re
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

BASE = Path(__file__).parent

# Paths
sum_nokal = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Summary_Report.txt"
sum_kal = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Summary_Report.txt"
sum_mon = BASE / "MON_DATA" / "Summary_Report.txt"

csv_nokal = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Table2_Burst_loss_statistics.csv"
csv_kal = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Table2_Burst_loss_statistics.csv"
csv_mon = BASE / "MON_DATA" / "Table2_Burst_loss_statistics.csv"

# Helper to extract packets sent per frequency from summary txt
rate_re = re.compile(r"^(\d+) Hz Test:")
sent_re = re.compile(r"^\s*Packets Sent:\s*(\d+)")

def extract_sent(path: Path):
    sent = {}
    current_rate = None
    for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        m_rate = rate_re.match(line.strip())
        if m_rate:
            current_rate = int(m_rate.group(1))
            continue
        m_sent = sent_re.match(line)
        if m_sent and current_rate is not None:
            sent[current_rate] = int(m_sent.group(1))
            current_rate = None
    return sent

sent_nokal = extract_sent(sum_nokal)
sent_kal = extract_sent(sum_kal)
sent_mon = extract_sent(sum_mon)

nokal = pd.read_csv(csv_nokal)
kal = pd.read_csv(csv_kal)
mon = pd.read_csv(csv_mon)

rates = [100, 200, 300, 400, 500]
labels = [str(r) for r in rates]

"""
Compute the number of burst-loss events where burst length > 2
This sums Burst-3, Burst-4, and Burst-5+ for each frequency.
"""

burst_gt2_cols = ["Burst-3 (triplets)", "Burst-4 (quads)", "Burst-5+ (5+)"]

def count_bursts_gt2(df_row):
    return int(sum(df_row[c] for c in burst_gt2_cols))

counts_gt2_nokal = []
counts_gt2_kal = []
counts_gt2_mon = []

for r in rates:
    row_n = nokal[nokal["Frequency (Hz)"] == r].iloc[0]
    row_k = kal[kal["Frequency (Hz)"] == r].iloc[0]
    row_m = mon[mon["Frequency (Hz)"] == r].iloc[0]
    counts_gt2_nokal.append(count_bursts_gt2(row_n))
    counts_gt2_kal.append(count_bursts_gt2(row_k))
    counts_gt2_mon.append(count_bursts_gt2(row_m))

x = range(len(rates))
width = 0.25
colors = {"nokal": "#0072B2", "kal": "#D55E00", "mon": "#009E73"}

plt.figure(figsize=(9, 5))
plt.bar([i - width for i in x], counts_gt2_nokal, width=width, color=colors["nokal"], label="ESP32 no Kalman (TEST1)")
plt.bar(x, counts_gt2_kal, width=width, color=colors["kal"], label="ESP32 + EKF (TEST4)")
plt.bar([i + width for i in x], counts_gt2_mon, width=width, color=colors["mon"], label="Monitored teleop (MON_DATA)")

plt.xticks(x, labels)
plt.xlabel("Command Rate [Hz]")
plt.ylabel("Number of burst-loss events (>2 packets)")
plt.title("Burst-loss events (>2 packets) vs Command Rate")
plt.legend(loc="upper right")
plt.grid(axis="y", linestyle="--", alpha=0.5)
plt.tight_layout()

plt.savefig("bursts_gt2_count.png", dpi=300)

# Also print the counts table to console for quick reference
print("Frequency (Hz), ESP32 no Kalman (>2), ESP32 + EKF (>2), Monitored (>2)")
for i, r in enumerate(rates):
    print(f"{r}, {counts_gt2_nokal[i]}, {counts_gt2_kal[i]}, {counts_gt2_mon[i]}")
plt.show()
