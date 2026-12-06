# ESP-NOW Transmission Quick Test Guide

## 🚀 Quick Start (5 minutes)

### Step 1: Setup Monitor Mode
```bash
cd /mnt/hgfs/bilateral_teleop
sudo ./prep.sh wlp1s0
```

### Step 2: Match WiFi Channel
```bash
# Set to match your ESP32 (usually channel 1)
sudo iwconfig wlp1s0 channel 1

# Verify
iwconfig wlp1s0 | grep Channel
```

### Step 3: Test Reception (RX)
```bash
cd computer_monitor/c_implementation
sudo ./espnow_receiver wlp1s0
# Ctrl+C after seeing some packets
```

### Step 4: Test Transmission (TX)
```bash
# Replace with your ESP32 MAC
sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4
```

### Step 5: Full Bidirectional Test
```bash
sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4
```

## 📝 Expected Output

### Good RX (Step 3):
```
✓ Motor 1: position=1.234, velocity=0.567, torque=0.123 (seq=100)
✓ Motor 2: position=2.345, velocity=0.678, torque=0.234 (seq=101)
```

### Good TX (Step 4):
```
✓ Sent 200 bytes successfully!
```

### Good Bidirectional (Step 5):
```
Step 1: [packets received]
Step 2: [sent successfully]
Step 3: [packets received]
✓ Bidirectional communication is working!
```

## 🐛 Troubleshooting

| Problem | Solution |
|---------|----------|
| No RX packets | 1. Check monitor mode: `iwconfig wlp1s0`<br>2. Check ESP32 is powered<br>3. Check channel match |
| TX sent but ESP32 silent | 1. **Check channel match** (most common)<br>2. Check ESP32 has your PC MAC as peer<br>3. Check ESP32 serial for errors |
| "Interface not found" | Replace `wlp1s0` with your WiFi interface:<br>`iwconfig` to list all |
| Permission denied | Use `sudo` for all commands |

## 🔧 ESP32 Configuration Checklist

### On your ESP32, ensure:

1. **WiFi Channel set explicitly**:
   ```cpp
   esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
   ```

2. **PC MAC added as peer**:
   ```cpp
   // Get PC MAC: ifconfig wlp1s0 | grep ether
   uint8_t pc_mac[6] = {0xXX, 0xXX, 0xXX, 0xXX, 0xXX, 0xXX};
   
   esp_now_peer_info_t peer;
   memcpy(peer.peer_addr, pc_mac, 6);
   peer.channel = 1;  // Match your channel
   peer.encrypt = false;
   esp_now_add_peer(&peer);
   ```

3. **ESP-NOW receive callback registered**:
   ```cpp
   esp_now_register_recv_cb(onDataRecv);
   ```

4. **Serial output enabled** (for debugging):
   ```cpp
   Serial.begin(115200);
   ```

## 📊 Verification Commands

```bash
# Check monitor mode
iwconfig wlp1s0 | grep Mode
# Should show: Mode:Monitor

# Check channel
iwconfig wlp1s0 | grep Channel
# Should match ESP32 channel

# Check your PC MAC
ifconfig wlp1s0 | grep ether
# This MAC must be registered as peer on ESP32

# Monitor traffic with tcpdump
sudo tcpdump -i wlp1s0 -e -n | grep -i espressif

# Monitor with Wireshark
sudo wireshark -i wlp1s0 -k
# Filter: wlan.fc.type == 0 && wlan.fc.subtype == 13
```

## 🎯 Success Criteria

✅ **RX Working**: `espnow_receiver` shows motor data updates  
✅ **TX Working**: ESP32 serial shows "Received command" messages  
✅ **Bidirectional**: Both of the above, plus ESP32 responds to commands  

## 📚 Related Files

- `test_espnow_tx.c` - Standalone TX test (send one packet)
- `test_bidirectional.sh` - Automated RX→TX→RX test
- `espnow_receiver.c` - Standalone RX test (receive and print)
- `bilateral_teleop_full_c.c` - Full control system
- `ESPNOW_TX_SOLUTION.md` - Detailed technical explanation

## 💡 Pro Tips

1. **Always verify channel match first** - this is the #1 issue
2. **Use `test_bidirectional.sh` for quick validation**
3. **Check ESP32 serial output** - it will tell you if packets arrive
4. **tcpdump is your friend** - see what's actually on the air
5. **Start simple** - use `test_espnow_tx` before running full control

## 🚨 Common Mistakes

❌ **Forgetting to add PC MAC as peer on ESP32**  
❌ **Channel mismatch** (PC on channel 6, ESP32 on channel 1)  
❌ **Wrong MAC address** (typo in command line)  
❌ **Not running as root** (forgot `sudo`)  
❌ **Interface not in monitor mode**  

## ⏱️ Typical Workflow

1. Power on ESP32 ✅
2. Run `prep.sh` ✅  
3. Set channel ✅
4. Test RX ✅
5. Test TX ✅
6. Run full system ✅

Total time: **< 2 minutes** once you know the workflow!
