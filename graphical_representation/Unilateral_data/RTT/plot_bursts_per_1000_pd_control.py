import re
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

BASE = Path(__file__).parent

# PD control only (no Kalman)
SUM_PD = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Summary_Report.txt"
CSV_PD = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Table2_Burst_loss_statistics.csv"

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

sent_pd = extract_sent(SUM_PD)

pd = pd.read_csv(CSV_PD)

rates = [100, 200, 300, 400, 500]
labels = [str(r) for r in rates]

# Columns
BURST2 = "Burst-2 (pairs)"
BURST3 = "Burst-3 (triplets)"
BURST4 = "Burst-4 (quads)"
BURST5 = "Burst-5+ (5+)"

color = "#0072B2"

# Compute normalized metric: bursts ≥2 per 1000 packets
ge2_pd = []

for r in rates:
    row = pd[pd["Frequency (Hz)"] == r].iloc[0]
    bursts_ge2 = row[BURST2] + row[BURST3] + row[BURST4] + row[BURST5]
    denom = max(1, sent_pd.get(r, 1))
    ge2_pd.append(bursts_ge2 / denom * 1000.0)

# Single subplot for ≥2 per 1000
fig, ax = plt.subplots(1, 1, figsize=(6, 4.5))

x = range(len(rates))
width = 0.5

ax.bar(x, ge2_pd, width=width, color=color, label="ESP32 PD Control (NOKAL)")
ax.set_title("PD Control: Bursts ≥2 per 1000 packets")
ax.set_ylabel("Events per 1000 packets")
ax.set_xticks(list(x))
ax.set_xticklabels(labels)
ax.set_xlabel("Command Rate [Hz]")
ax.grid(axis="y", linestyle="--", alpha=0.5)

ax.legend(loc="best", frameon=True)
fig.tight_layout()

fig.savefig("bursts_ge2_per_1000_pd_control.png", dpi=300)
plt.show()
