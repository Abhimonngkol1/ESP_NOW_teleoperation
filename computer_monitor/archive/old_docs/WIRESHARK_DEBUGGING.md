# Using Wireshark to Debug WiFi Monitor Mode Issues

When your WiFi dongle intermittently fails to capture packets in monitor mode, Wireshark is the definitive tool to determine if it's a **hardware issue** or a **software/filter issue**.

---

## Quick Start

### 1. Install Wireshark
```bash
sudo apt update
sudo apt install wireshark
```

During installation, say **YES** to allowing non-superusers to capture packets (optional, but convenient).

### 2. Put Interface in Monitor Mode
```bash
cd /mnt/hgfs/bilateral_teleop/computer_monitor
sudo bash prep.sh wlp1s0 1
```

### 3. Launch Wireshark
```bash
# Launch with GUI
sudo wireshark -i wlp1s0 -k

# Or use tshark (command-line version)
sudo tshark -i wlp1s0
```

---

## What to Look For

### Test 1: Can You See ANY Packets?

**Start Wireshark and wait 10 seconds.**

#### ✅ If you see packets:
- **Hardware is WORKING** ✓
- The dongle can capture in monitor mode
- Problem is likely in Python/Scapy/ESPythoNOW filtering

#### ❌ If you see ZERO packets:
- **Hardware/driver issue** ✗
- The dongle is NOT capturing in monitor mode
- Need to:
  1. Try different USB port
  2. Update drivers
  3. Replace with better WiFi dongle

---

### Test 2: Can You See ESP-NOW Packets?

Apply this Wireshark filter to look for ESP-NOW packets:
```
wlan.fc.type == 0 && wlan.fc.subtype == 13
```

**What this means:**
- `wlan.fc.type == 0` → Management frame
- `wlan.fc.subtype == 13` → Action frame (ESP-NOW uses this)

#### ✅ If you see packets with this filter:
- **ESP32s are transmitting** ✓
- Your Python filter might be wrong
- Check ESPythoNOW filter string

#### ❌ If you see NO packets with this filter:
- ESP32s might not be transmitting
- ESP32s might be on a different channel
- Try scanning channels: `sudo python3 test_channel_scan.py wlp1s0`

---

### Test 3: Check Packet Rate

Look at Wireshark's bottom status bar:
```
Packets: 5240    Displayed: 5240    Dropped: 0
```

**Expected rates:**
- 2 ESP32s @ 500Hz = **~1000 packets/second**
- 2 ESP32s @ 50Hz = **~100 packets/second**

#### ⚠️ If "Dropped" is NOT zero:
- Dongle/driver is **overwhelmed**
- Can't keep up with packet rate
- Solutions:
  1. Reduce ESP32 transmission rate
  2. Use faster computer/VM
  3. Use better WiFi dongle

---

## Step-by-Step Debugging Workflow

### Step 1: Basic Packet Capture Test
```bash
# Prepare interface
sudo bash prep.sh wlp1s0 1

# Start Wireshark
sudo wireshark -i wlp1s0 -k
```

**Wait 10 seconds and observe:**
- Do you see ANY WiFi packets?
- What's the packet rate? (bottom-right corner)

---

### Step 2: Filter for ESP-NOW
**In Wireshark, apply filter:**
```
wlan.fc.type == 0 && wlan.fc.subtype == 13
```

**Observe:**
- How many packets match?
- What are the source MACs?
- What's the packet size?

---

### Step 3: Inspect Packet Contents
**Right-click a packet → Follow → UDP Stream** (or examine in packet details)

**Check for ESP-NOW signature:**
```
Hex: 7f 18 fe 34
```

This 4-byte signature appears at offset 24 in the packet (after the 802.11 header).

---

### Step 4: Compare with Python Script

**Run your diagnostic script:**
```bash
sudo python3 diagnose_espnow_packets.py wlp1s0
```

**Compare results:**

| Condition | Wireshark | Python Script | Diagnosis |
|-----------|-----------|---------------|-----------|
| See packets | ✅ Yes | ✅ Yes | Everything working! |
| See packets | ✅ Yes | ❌ No | **Python filter wrong** |
| See packets | ❌ No | ❌ No | **Hardware broken** |
| Intermittent | ⚠️ Sometimes | ⚠️ Sometimes | **Hardware unreliable** |

---

## Common Wireshark Filters for ESP-NOW

### See ALL management frames:
```
wlan.fc.type == 0
```

### See ONLY ESP-NOW frames:
```
wlan.fc.type == 0 && wlan.fc.subtype == 13 && wlan[24:4] == 7f:18:fe:34
```

### Filter by ESP32 MAC address:
```
wlan.sa == XX:XX:XX:XX:XX:XX
```
(Replace XX:XX:XX:XX:XX:XX with your ESP32's MAC)

### Exclude broadcast:
```
wlan.da != ff:ff:ff:ff:ff:ff
```

---

## Troubleshooting Intermittent Capture

If Wireshark **sometimes** sees packets and **sometimes** doesn't:

### 1. USB Power Issue (Most Common!)
**Symptoms:**
- Works for a few seconds, then stops
- Works when first plugged in, then fails
- Works on some USB ports, not others

**Solution:**
```bash
# Try powered USB hub
# Try USB 2.0 port instead of USB 3.0
# Try different USB port
```

### 2. VM Resource Starvation
**Symptoms:**
- High CPU usage in VM
- Slow packet capture
- Dropped packets

**Solution:**
- Allocate more CPU cores to VM
- Allocate more RAM to VM
- Reduce other running processes

### 3. Driver Instability
**Symptoms:**
- Random disconnects
- Interface goes down
- Kernel errors in `dmesg`

**Solution:**
```bash
# Check kernel logs
dmesg | tail -50

# Update drivers
sudo apt update && sudo apt upgrade

# Reboot
sudo reboot
```

### 4. WiFi Dongle Overheating
**Symptoms:**
- Works for 1-2 minutes, then stops
- Dongle feels hot to touch

**Solution:**
- Use dongle with heatsink
- Improve airflow around dongle
- Use extension cable to move dongle away from heat sources

---

## Recommended WiFi Dongles

Based on monitor mode reliability:

### ⭐ BEST (Near 100% reliability):
- **Alfa AWUS036NHA** (Atheros AR9271) - $30-40
- **TP-Link TL-WN722N v1** (Atheros AR9271) - $15-25
  - ⚠️ Avoid v2/v3 (different chipset)

### ✅ GOOD:
- **Alfa AWUS036ACH** (RTL8812AU) - $40-50
- **Panda PAU09** (Ralink RT5572) - $20-30

### ❌ AVOID:
- **Realtek RTL8188EU/RTL8188FU** - Poor monitor mode
- **Generic cheap USB WiFi** - Unreliable drivers

---

## Command-Line Alternative (tshark)

If you can't use Wireshark GUI, use `tshark`:

### Capture for 10 seconds:
```bash
sudo tshark -i wlp1s0 -a duration:10
```

### Count ESP-NOW packets:
```bash
sudo tshark -i wlp1s0 -a duration:10 -Y "wlan.fc.type == 0 && wlan.fc.subtype == 13" | wc -l
```

### Save to file for later analysis:
```bash
sudo tshark -i wlp1s0 -w /tmp/capture.pcap -a duration:10
wireshark /tmp/capture.pcap  # Open later
```

---

## Diagnosis Decision Tree

```
Start Wireshark
     |
     v
See ANY packets?
     |
     +--- NO --> Hardware issue
     |          • Try different USB port
     |          • Update drivers
     |          • Replace dongle
     |
     +--- YES --> Apply ESP-NOW filter
                      |
                      v
                 See ESP-NOW packets?
                      |
                      +--- NO --> ESP32 issue
                      |          • Check ESP32 serial output
                      |          • Verify channel
                      |          • Run channel scan
                      |
                      +--- YES --> Run Python script
                                       |
                                       v
                                  Python sees packets?
                                       |
                                       +--- NO --> Python filter issue
                                       |          • Check ESPythoNOW filter
                                       |          • Verify Scapy version
                                       |
                                       +--- YES --> Success! 🎉
```

---

## Next Steps

1. **Run hardware diagnostic:**
   ```bash
   sudo bash test_dongle_hardware.sh wlp1s0 1
   ```

2. **Start Wireshark:**
   ```bash
   sudo wireshark -i wlp1s0 -k
   ```

3. **Compare with Python:**
   ```bash
   sudo python3 diagnose_espnow_packets.py wlp1s0
   ```

4. **If Wireshark works but Python doesn't:**
   - Post Wireshark packet details
   - Check ESPythoNOW filter
   - Verify packet structure

5. **If Wireshark doesn't work:**
   - Hardware is the problem
   - Replace WiFi dongle
   - See "Recommended WiFi Dongles" above
