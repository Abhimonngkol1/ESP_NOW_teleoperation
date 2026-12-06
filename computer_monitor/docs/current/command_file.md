# Step 1: Prepare WiFi interface in monitor mode
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo bash prep.sh wlp1s0 1

# Step 3: Test basic WiFi reception
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo python3 test_any_wifi.py wlp1s0

# Step 4: Hardware reliability test (NEW - for intermittent issues!)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo bash test_dongle_hardware.sh wlp1s0 1

# Step 5: Wireshark packet inspection (if hardware test shows issues)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo wireshark -i wlp1s0 -k

# Step 6: Diagnose ESP-NOW packet reception
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo python3 diagnose_espnow_packets.py wlp1s0

# Step 7: Build fast C library (ONE TIME SETUP - MUST DO THIS FIRST!)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && gcc -O3 -Wall -Wextra -shared -fPIC -o libespnow_fast.so espnow_fast.c -lpthread

# Step 7b: Also compile standalone espnow_receiver (for testing)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && gcc -o espnow_receiver espnow_receiver.c -O3 -Wall

# Step 8: Run main monitor (no research logging)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo python3 monitor_with_metrics.py

# Step 9: Run FAST C implementation (broadcast mode - AFTER building in Step 7!)
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo ./espnow_receiver wlp1s0
cd /mnt/hgfs/bilateral_teleop/computer_monitor && sudo python3 monitor_fast_c.py wlp1s0

# Comparison script
sudo python3 compare_performance.py wlp1s0

# Testing
sudo python3 test_fast_setup.py