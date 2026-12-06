import csv

rates = [100, 200, 300]

# ESP32_NOKAL_TEST1
loss_nokal = {100: 1.90, 200: 2.16, 300: 2.16}
mean_nokal = {100: 8825.4, 200: 4303.5, 300: 3799.8}
jitter_nokal = {100: 3806.8, 200: 2650.5, 300: 2147.3}
p95_nokal = {100: 17288.3, 200: 9717.5, 300: 9007.0}

# ESP32_KAL_TEST4
loss_kal = {100: 15.91, 200: 17.41, 300: 19.88}
mean_kal = {100: 3912.8, 200: 3880.5, 300: 2287.2}
jitter_kal = {100: 655.0, 200: 705.1, 300: 713.0}
p95_kal = {100: 5097.4, 200: 5096.3, 300: 3636.3}

# MON_DATA
loss_mon = {100: 1.43, 200: 3.87, 300: 8.16}
mean_mon = {100: 6449.3, 200: 3644.8, 300: 3125.6}
jitter_mon = {100: 6129.9, 200: 3175.1, 300: 2421.5}
p95_mon = {100: 18783.2, 200: 8859.2, 300: 8281.1}

systems = [
    ("ESP32 no Kalman (RTT)", loss_nokal, mean_nokal, jitter_nokal, p95_nokal),
    ("ESP32 + EKF (control loop)", loss_kal, mean_kal, jitter_kal, p95_kal),
    ("Monitored teleop (control loop)", loss_mon, mean_mon, jitter_mon, p95_mon),
]

rows = []
for name, loss, mean, jitter, p95 in systems:
    avg_loss = sum(loss[r] for r in rates) / len(rates)
    avg_mean = sum(mean[r] for r in rates) / len(rates)
    avg_jitter = sum(jitter[r] for r in rates) / len(rates)
    avg_p95 = sum(p95[r] for r in rates) / len(rates)
    rows.append({
        "System": name,
        "Avg Loss 100-300 Hz (%)": f"{avg_loss:.2f}",
        "Avg Mean Latency 100-300 Hz (μs)": f"{avg_mean:.1f}",
        "Avg Jitter 100-300 Hz (μs)": f"{avg_jitter:.1f}",
        "Avg P95 100-300 Hz (μs)": f"{avg_p95:.1f}",
    })

with open("operational_band_summary.csv", "w", newline="", encoding="utf-8") as f:
    writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
    writer.writeheader()
    writer.writerows(rows)

print("Wrote operational_band_summary.csv")
