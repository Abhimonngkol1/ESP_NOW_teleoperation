import re
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

BASE = Path(__file__).parent

# ========== DATA SOURCES ==========
SUM_KAL = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Summary_Report.txt"
SUM_MON = BASE / "MON_DATA" / "Summary_Report.txt"
SUM_PD = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Summary_Report.txt"
CSV_KAL = BASE / "ESP32_KAL" / "ESP32_KAL_TEST4" / "Table2_Burst_loss_statistics.csv"
CSV_MON = BASE / "MON_DATA" / "Table2_Burst_loss_statistics.csv"
CSV_PD = BASE / "ESP_32_NOKAL" / "ESP32_NOKAL_TEST1" / "Table2_Burst_loss_statistics.csv"

# ========== PACKET LOSS DATA (hardcoded) ==========
loss_nokal = [1.90, 2.16, 2.16, 4.20, 5.35]
loss_kal = [15.91, 17.41, 19.88, 21.36, 22.32]
loss_mon = [1.10, 4.80, 6.90, 17.40, 23.50]

# ========== BURST DATA ==========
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

# Burst columns
BURST2 = "Burst-2 (pairs)"
BURST3 = "Burst-3 (triplets)"
BURST4 = "Burst-4 (quads)"
BURST5 = "Burst-5+ (5+)"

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

# ========== PLOTTING (side by side) ==========
# Use default matplotlib colors (same as packet_loss_combined)
fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(14, 4.5))

x = range(len(rates))
width = 0.25

# Left plot: Packet Loss
ax1.bar([i - width for i in x], loss_nokal, width=width, label="ESP32 Direct")
ax1.bar(x, loss_kal, width=width, label="ESP32 Direct + EKF")
ax1.bar([i + width for i in x], loss_mon, width=width, label="Central Monitor")
ax1.set_xticks(list(x))
ax1.set_xticklabels(labels)
ax1.set_xlabel("Command Rate [Hz]")
ax1.set_ylabel("Packet Loss [%]")
ax1.set_ylim(0, max(loss_kal) + 5)
ax1.set_title("Packet Loss vs Command Rate")
ax1.legend(loc="best", frameon=True)
ax1.grid(axis="y", linestyle="--", alpha=0.5)

# Right plot: Bursts ≥2 per 1000 packets
ax2.bar([i - width for i in x], ge2_pd, width=width, label="ESP32 Direct")
ax2.bar(x, ge2_kal, width=width, label="ESP32 Direct + EKF")
ax2.bar([i + width for i in x], ge2_mon, width=width, label="Central Monitor")
ax2.set_xticks(list(x))
ax2.set_xticklabels(labels)
ax2.set_xlabel("Command Rate [Hz]")
ax2.set_ylabel("Events per 1000 packets")
ax2.set_title("Bursts ≥2 per 1000 packets")
ax2.legend(loc="best", frameon=True)
ax2.grid(axis="y", linestyle="--", alpha=0.5)

fig.tight_layout()
fig.savefig("loss_and_bursts_combined.png", dpi=300)
plt.show()
