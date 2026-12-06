import matplotlib.pyplot as plt

rates = [100, 200, 300, 400, 500]

# Loss (%)
loss_nokal = [1.90, 2.16, 2.16, 4.20, 5.35]
loss_kal = [15.91, 17.41, 19.88, 21.36, 22.32]
loss_mon = [1.43, 3.87, 8.16, 15.16, 21.77]

# Mean latency / RTT (μs)
mean_nokal = [8825.4, 4303.5, 3799.8, 3317.6, 3028.8]
mean_kal = [3912.8, 3880.5, 2287.2, 2200.3, 2065.3]
mean_mon = [6449.3, 3644.8, 3125.6, 2746.1, 2424.0]

colors = {"nokal": "#0072B2", "kal": "#D55E00", "mon": "#009E73"}
markers = {"nokal": "o", "kal": "s", "mon": "^"}

plt.figure(figsize=(8, 6))

# Plot each system's points with annotations for Hz
for sys, loss, mean, color, marker, label in [
    ("nokal", loss_nokal, mean_nokal, colors["nokal"], markers["nokal"], "ESP32 no Kalman (RTT)"),
    ("kal", loss_kal, mean_kal, colors["kal"], markers["kal"], "ESP32 + EKF (control loop)"),
    ("mon", loss_mon, mean_mon, colors["mon"], markers["mon"], "Monitored teleop (control loop)")
]:
    plt.scatter(mean, loss, color=color, marker=marker, label=label)
    for m, l, r in zip(mean, loss, rates):
        plt.annotate(f"{r} Hz", (m, l), textcoords="offset points", xytext=(5, -5), fontsize=8)

plt.xlabel("Mean latency / RTT [μs]")
plt.ylabel("Packet Loss [%]")
plt.title("Trade-off: Packet loss vs mean latency across rates")
plt.legend(loc="best")
plt.grid(True, linestyle="--", alpha=0.5)
plt.tight_layout()

plt.savefig("loss_vs_latency_scatter.png", dpi=300)
plt.show()
