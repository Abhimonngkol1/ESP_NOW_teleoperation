import matplotlib.pyplot as plt

# Packet loss percentages from Summary_Report.txt files
# ESP32_NOKAL_TEST1
loss_nokal = [1.90, 2.16, 2.16, 4.20, 5.35]
# ESP32_KAL_TEST4
loss_kal = [15.91, 17.41, 19.88, 21.36, 22.32]
# Bilateral (Dual Dongle) data
loss_mon = [1.10,4.80,6.90,17.40,23.50]

rates = [100, 200, 300, 400, 500]
labels = ["100", "200", "300", "400", "500"]

x = range(len(rates))
width = 0.25

plt.figure(figsize=(8, 4))

plt.bar([i - width for i in x], loss_nokal, width=width, label="ESP32 Direct")
plt.bar(x, loss_kal, width=width, label="ESP32 Direct + EKF")
plt.bar([i + width for i in x], loss_mon, width=width, label="Central Monitor")

plt.xticks(x, labels)
plt.xlabel("Command Rate [Hz]")
plt.ylabel("Packet Loss [%]")
plt.ylim(0, max(loss_kal) + 5)
plt.title("Packet Loss vs Command Rate for Three Configurations")
plt.legend()
plt.grid(axis="y", linestyle="--", alpha=0.5)
plt.tight_layout()

plt.savefig("packet_loss_combined.png", dpi=300)
plt.show()
