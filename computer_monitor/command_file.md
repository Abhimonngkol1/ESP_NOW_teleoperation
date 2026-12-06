# Step 1: Prepare WiFi interface in monitor mode
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo bash prep.sh wlp1s0 1

# Step 2: Disable WiFi power management (IMPORTANT for stable reception!)
sudo iwconfig wlp1s0 power off

# Step 3: Test basic WiFi reception
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo python3 test_any_wifi.py wlp1s0

# Step 4: Hardware reliability test (NEW - for intermittent issues!)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo bash test_dongle_hardware.sh wlp1s0 1

# Step 5: Wireshark packet inspection (if hardware test shows issues)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo wireshark -i wlp1s0 -k

# Step 6: Diagnose ESP-NOW packet reception
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo python3 diagnose_espnow_packets.py wlp1s0

# Step 7a: Run main monitor - Python version (no research logging)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && echo "n" | sudo python3 monitor_with_metrics.py

# Step 7c: Run C receiver (FASTER, for high-rate 500Hz - continuous)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo ./espnow_receiver wlp1s0

# Step 8: Run FULL C implementation (bilateral control with Kalman, disturbance observer, adaptive control)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo ./bilateral_teleop_full_c wlp1s0

# Step 9: Test system (check compilation, dependencies, interface)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && bash test_system.sh