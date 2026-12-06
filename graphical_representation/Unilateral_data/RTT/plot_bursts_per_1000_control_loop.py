import re
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

BASE = Path(__file__).parent

# Control-loop systems + PD control
SUM_KAL = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Summary_Report.txt"
SUM_MON = BASE / "MON_DATA" / "Summary_Report.txt"
SUM_PD = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Summary_Report.txt"
CSV_KAL = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Table2_Burst_loss_statistics.csv"
CSV_MON = BASE / "MON_DATA" / "Table2_Burst_loss_statistics.csv"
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

sent_kal = extract_sent(SUM_KAL)
sent_mon = extract_sent(SUM_MON)
sent_pd = extract_sent(SUM_PD)

kal = pd.read_csv(CSV_KAL)
mon = pd.read_csv(CSV_MON)
pd_data = pd.read_csv(CSV_PD)

rates = [100, 200, 300, 400, 500]
labels = [str(r) for r in rates]

# Columns
BURST2 = "Burst-2 (pairs)"
BURST3 = "Burst-3 (triplets)"
BURST4 = "Burst-4 (quads)"
BURST5 = "Burst-5+ (5+)"

colors = {"kal": "#D55E00", "mon": "#009E73", "pd": "#0072B2"}

# Compute normalized metric: bursts ≥2 per 1000 packets
ge2_kal, ge2_mon, ge2_pd = [], [], []

for r in rates:
    rk = kal[kal["Frequency (Hz)"] == r].iloc[0]
    rm = mon[mon["Frequency (Hz)"] == r].iloc[0]
    rp = pd_data[pd_data["Frequency (Hz)"] == r].iloc[0]
    bursts_ge2_k = rk[BURST2] + rk[BURST3] + rk[BURST4] + rk[BURST5]
    bursts_ge2_m = rm[BURST2] + rm[BURST3] + rm[BURST4] + rm[BURST5]
    bursts_ge2_p = rp[BURST2] + rp[BURST3] + rp[BURST4] + rp[BURST5]
    denom_k = max(1, sent_kal.get(r, 1))
    denom_m = max(1, sent_mon.get(r, 1))
    denom_p = max(1, sent_pd.get(r, 1))
    ge2_kal.append(bursts_ge2_k / denom_k * 1000.0)
    ge2_mon.append(bursts_ge2_m / denom_m * 1000.0)
    ge2_pd.append(bursts_ge2_p / denom_p * 1000.0)

# Single subplot for ≥2 per 1000
fig, ax = plt.subplots(1, 1, figsize=(8, 4.5))

x = range(len(rates))
width = 0.25

ax.bar([i - width for i in x], ge2_pd, width=width, color=colors["pd"], label="ESP32 Direct")
ax.bar(x, ge2_kal, width=width, color=colors["kal"], label="ESP32 Direct + EKF")
ax.bar([i + width for i in x], ge2_mon, width=width, color=colors["mon"], label="Central Monitor")
ax.set_title("Bursts ≥2 per 1000 packets")
ax.set_ylabel("Events per 1000 packets")
ax.set_xticks(list(x))
ax.set_xticklabels(labels)
ax.set_xlabel("Command Rate [Hz]")
ax.grid(axis="y", linestyle="--", alpha=0.5)

ax.legend(loc="best", frameon=True)
fig.tight_layout()

fig.savefig(BASE / "bursts_ge2_per_1000_control_loop.png", dpi=300)
plt.show()
