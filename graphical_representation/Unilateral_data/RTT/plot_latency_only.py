import matplotlib.pyplot as plt

# Command rates
rates = [100, 200, 300, 400, 500]

# ESP32_NOKAL_TEST1 (RTT baseline)
mean_nokal = [3912.8, 3880.5, 2287.2, 2200.3, 2065.3]

# ESP32_KAL_TEST4 (teleop with EKF)
mean_kal = [8825.4, 4303.5, 3799.8, 3317.6, 3028.8]

# Bilateral (Dual Dongle) data
mean_mon = [6965.5, 3645.3, 3501.4, 2636.9, 2545.4]

# Colorblind-friendly colors
colors = {
    "nokal": "#0072B2",  # blue
    "kal": "#D55E00",    # orange
    "mon": "#009E73",    # green
}

fig, ax = plt.subplots(1, 1, figsize=(6.5, 4.5))

ax.plot(rates, mean_nokal, marker="o", color=colors["nokal"], label="ESP32 Direct")
ax.plot(rates, mean_kal, marker="s", color=colors["kal"], label="ESP32 Direct + EKF")
ax.plot(rates, mean_mon, marker="^", color=colors["mon"], label="Central Monitor")
ax.set_xlabel("Command Rate [Hz]")
ax.set_ylabel("Mean latency / RTT [μs]")
ax.set_title("Mean latency across architectures")
ax.grid(True, linestyle="--", alpha=0.5)

ax.legend(loc="best", frameon=True)
fig.tight_layout()

fig.savefig("latency_only.png", dpi=300)
plt.show()
