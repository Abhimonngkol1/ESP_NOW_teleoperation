# 📡 ESP-NOW Bidirectional Communication - Visual Guide

```
┌─────────────────────────────────────────────────────────────────────┐
│                    YOUR BILATERAL TELEOP SYSTEM                      │
│                                                                      │
│  ┌──────────────┐                                  ┌──────────────┐ │
│  │   Linux PC   │◄────── ESP-NOW Packets ─────────►│   ESP32      │ │
│  │  (wlp1s0)    │        WiFi Channel 1            │  Motors 1&2  │ │
│  │              │        Monitor Mode              │              │ │
│  └──────────────┘                                  └──────────────┘ │
│         │                                                   │        │
│         │ RX: Telemetry (position, velocity, torque)       │        │
│         │     ✅ WORKING                                    │        │
│         │                                                   │        │
│         │ TX: Commands (motor_id, torque_cmd)              │        │
│         │     ✅ NOW WORKING!                               │        │
│         │                                                   │        │
└─────────────────────────────────────────────────────────────────────┘
```

---

## 📦 Packet Format (What We Send)

```
┌─────────────────────────────────────────────────────────────┐
│ RADIOTAP HEADER (38 bytes)                                  │
│ ┌─────────────────────────────────────────────────────────┐ │
│ │ • Length: 0x0026 (38 bytes)                             │ │
│ │ • Flags: TX parameters (channel, rate, etc.)            │ │
│ │ • Purpose: Tell WiFi driver HOW to transmit             │ │
│ └─────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────┘
         ↓
┌─────────────────────────────────────────────────────────────┐
│ 802.11 MAC HEADER (24 bytes)                                │
│ ┌─────────────────────────────────────────────────────────┐ │
│ │ • Frame Control: 0xd0 (Management, Action)              │ │
│ │ • Address 1: ESP32 MAC (destination)                    │ │
│ │ • Address 2: PC MAC (source)                            │ │
│ │ • Address 3: PC MAC (BSSID)                             │ │
│ │ • Purpose: Standard WiFi frame addressing               │ │
│ └─────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────┘
         ↓
┌─────────────────────────────────────────────────────────────┐
│ ACTION FRAME BODY (15 bytes)                                │
│ ┌─────────────────────────────────────────────────────────┐ │
│ │ • Category: 0x7f (Vendor Specific)                      │ │
│ │ • OUI: 0x18fe34 (Espressif)                             │ │
│ │ • Vendor Data: 4 random bytes                           │ │
│ │ • Purpose: Identify as ESP-NOW packet                   │ │
│ └─────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────┘
         ↓
┌─────────────────────────────────────────────────────────────┐
│ ESP-NOW PAYLOAD ELEMENT (9+ bytes)                          │
│ ┌─────────────────────────────────────────────────────────┐ │
│ │ • Element ID: 0xdd (Vendor Specific)                    │ │
│ │ • Length: 4 + sizeof(YourData)                          │ │
│ │ • OUI: 0x18fe34                                         │ │
│ │ • Type: 0x04 (ESP-NOW data)                             │ │
│ │ • YOUR DATA: MotorCommand struct                        │ │
│ │   ├─ motor_id (uint8_t)                                 │ │
│ │   └─ torque_cmd (float)                                 │ │
│ └─────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────┘
         ↓
┌─────────────────────────────────────────────────────────────┐
│ PADDING (to reach ~200 bytes)                               │
│ • 0x00 bytes to pad packet to minimum size                  │
└─────────────────────────────────────────────────────────────┘

Total: ~200 bytes transmitted over WiFi
```

---

## 🔄 How It Works

### Before (Broken ❌)

```
bilateral_teleop_full_c
    │
    ├─ receive_packet()  ✅ WORKING
    │   └─ Gets telemetry from ESP32
    │
    └─ send_motor_command()  ❌ BROKEN
        └─ Sent Ethernet frame
            └─ ESP32 never received it
```

### After (Working ✅)

```
bilateral_teleop_full_c
    │
    ├─ receive_packet()  ✅ WORKING
    │   └─ Gets telemetry from ESP32
    │
    └─ send_motor_command()  ✅ NOW WORKING!
        └─ Sends proper 802.11 + radiotap frame
            └─ ESP32 receives and processes it!
```

---

## 🚦 Step-by-Step: What Happens

### 1. Setup Phase

```
┌──────────┐
│   PC     │  sudo ifconfig wlp1s0 down
│          │  sudo iwconfig wlp1s0 mode monitor
│          │  sudo ifconfig wlp1s0 up
│          │  sudo iwconfig wlp1s0 channel 1
└────┬─────┘
     │
     ├─ WiFi interface now in MONITOR mode
     ├─ Can receive all WiFi packets
     └─ Can inject custom 802.11 frames
```

### 2. ESP32 Transmission (RX on PC)

```
┌──────────┐                          ┌──────────┐
│  ESP32   │─────── ESP-NOW ─────────►│   PC     │
│          │   (every 4ms)            │          │
│          │   • Motor 1 telemetry    │ RX:      │
│          │   • Motor 2 telemetry    │ ✅ 500/s │
└──────────┘                          └──────────┘
```

### 3. PC Transmission (TX from PC) - NEW! ✅

```
┌──────────┐                          ┌──────────┐
│   PC     │─────── ESP-NOW ─────────►│  ESP32   │
│          │   (every 4ms)            │          │
│ TX:      │   • Motor 1 command      │ RX:      │
│ ✅ 250Hz │   • Motor 2 command      │ ✅ Works!│
└──────────┘                          └──────────┘
```

### 4. Control Loop (Bidirectional)

```
       ┌─────────────────────────────────────┐
       │                                     │
       │   ┌──────────┐       ┌──────────┐  │
       │   │  ESP32   │       │   PC     │  │
       └───┤  Motor 1 ├──────►│          ├──┘
           └──────────┘       │ Control  │
        ┌─────────────────────┤  Loop    │
        │  ┌──────────┐       │          │
        └─►│  ESP32   │◄──────┤ 250 Hz   │
           │  Motor 2 │       └──────────┘
           └──────────┘
           
    • ESP32s send telemetry to PC
    • PC calculates bilateral control
    • PC sends torque commands back
    • Full haptic feedback loop!
```

---

## 🧪 Testing Workflow

### Step 1: Test RX (Verify ESP32 → PC)

```
┌─────────┐
│ Terminal│  sudo ./espnow_receiver wlp1s0
└────┬────┘
     │
     ├─ You see: Motor telemetry scrolling
     ├─ Packet rate: 500+ pkt/s
     └─ Parse errors: 0
     
✅ RX is working!
```

### Step 2: Test TX (Verify PC → ESP32)

```
┌─────────┐
│ Terminal│  sudo ./test_espnow_tx wlp1s0 A8:42:E3:CA:2D:E4
└────┬────┘
     │
     ├─ You see: "✓ Sent 200 bytes successfully!"
     │
     └─ ESP32 Serial: "Received ESP-NOW packet from PC"
     
✅ TX is working!
```

### Step 3: Test Bidirectional (Automated)

```
┌─────────┐
│ Terminal│  sudo ./test_bidirectional.sh wlp1s0 A8:42:E3:CA:2D:E4
└────┬────┘
     │
     ├─ Step 1: Listen (5s) ───────► Packets received ✅
     ├─ Step 2: Send command ──────► Sent successfully ✅
     └─ Step 3: Listen (5s) ───────► Packets received ✅
     
✅ Bidirectional working!
```

---

## 🐛 Troubleshooting Visual

### Issue: No TX Success

```
Problem:
┌──────────┐                          ┌──────────┐
│   PC     │─────── ESP-NOW ──────X   │  ESP32   │
│          │   Sent but not           │          │
│          │   received               │ Silent   │
└──────────┘                          └──────────┘

Check:
1. Channel Match?
   PC: iwconfig wlp1s0 → Channel 1
   ESP32: esp_wifi_get_channel() → Channel 1?
   
2. ESP32 Has PC MAC as Peer?
   ESP32: esp_now_is_peer_exist(pc_mac) → true?
   
3. Monitor Mode?
   PC: iwconfig wlp1s0 → Mode:Monitor?
```

### Issue: No RX Success

```
Problem:
┌──────────┐                          ┌──────────┐
│  ESP32   │─────── ESP-NOW ──────X   │   PC     │
│          │   Sending but            │          │
│          │   PC not seeing          │ No pkts  │
└──────────┘                          └──────────┘

Check:
1. Monitor Mode?
   iwconfig wlp1s0 → Mode:Monitor?
   
2. BPF Filter OK?
   Code checks for OUI 18:fe:34?
   
3. ESP32 Transmitting?
   ESP32 Serial: "Sending..." messages?
```

---

## 📊 Performance Visualization

### Good Performance

```
Packet Flow:
ESP32 ──►  500 pkt/s  ──► PC
         (Telemetry)
         
PC    ──►  250 pkt/s  ──► ESP32
         (Commands)

Timing:
├─┤ 4ms  ├─┤ 4ms  ├─┤ 4ms  ├─┤   (Telemetry arrival)
  ├─┤ 4ms  ├─┤ 4ms  ├─┤ 4ms     (Command sent)
  
Latency: < 10ms  ✅
Loss:    < 5%    ✅
```

### Poor Performance (Needs Attention)

```
Packet Flow:
ESP32 ──►  < 100 pkt/s  ──► PC
         (Slow!)
         
PC    ──►  Errors  ──X  ESP32
         (Not working)

Timing:
├─────────┤ 50ms  ├─────────┤   (Missed packets)
  
Latency: > 50ms  ❌
Loss:    > 20%   ❌
```

---

## 🎯 File Structure Visual

```
bilateral_teleop/
│
├─ 📄 TX_COMPLETE.md ◄──────────── START HERE!
├─ 📄 TX_FILES_INDEX.md
├─ 📄 COMMAND_CHEAT_SHEET.md
├─ 📄 MASTER_INDEX.md
│
└─ computer_monitor/
   └─ c_implementation/
      │
      ├─ 🔧 bilateral_teleop_full_c.c ◄─ Production (TX+RX)
      │                                  ✅ send_motor_command() FIXED
      │
      ├─ 🔧 test_espnow_tx.c ◄────────── Test TX only
      ├─ 📦 test_espnow_tx ◄──────────── Compiled binary
      │
      ├─ 🔧 espnow_receiver.c ◄────────── Test RX only
      ├─ 📦 espnow_receiver ◄──────────── Compiled binary
      │
      ├─ 📜 test_bidirectional.sh ◄───── Automated test
      │
      ├─ 📄 ESPNOW_TX_SOLUTION.md ◄───── Technical docs
      ├─ 📄 QUICK_TEST_TX.md ◄────────── Quick guide
      └─ 📄 VISUAL_GUIDE.md ◄─────────── This file!
```

---

## ✅ Success Checklist

```
Before Starting:
[ ] ESP32 powered on and running firmware
[ ] PC WiFi dongle supports monitor mode
[ ] Know your ESP32 MAC address

Setup:
[ ] Run: sudo ./prep.sh wlp1s0
[ ] Check: iwconfig wlp1s0 | grep Monitor
[ ] Set channel: sudo iwconfig wlp1s0 channel 1

Test RX:
[ ] Run: sudo ./espnow_receiver wlp1s0
[ ] See: Motor telemetry scrolling
[ ] Check: Packet rate > 100/s

Test TX:
[ ] ESP32 has PC MAC as peer ← CRITICAL!
[ ] Run: sudo ./test_espnow_tx wlp1s0 <MAC>
[ ] Check: ESP32 serial shows "Received"

Production:
[ ] Run: sudo ./bilateral_teleop_full_c wlp1s0
[ ] Check: Control loop running at 250 Hz
[ ] Monitor: data/*.csv for logs
```

---

## 🎊 RESULT

```
┌────────────────────────────────────────────────────────────┐
│                                                            │
│              ✅ BIDIRECTIONAL WORKING! ✅                  │
│                                                            │
│   ESP32 ◄──────── Telemetry ──────────► PC                │
│                                                            │
│   ESP32 ◄────── Commands ─────────────► PC                │
│                                                            │
│            Full Haptic Feedback Loop                       │
│             250 Hz Control Frequency                       │
│                 Production Ready!                          │
│                                                            │
└────────────────────────────────────────────────────────────┘
```

---

**Created:** December 9, 2025  
**For:** Quick visual understanding of the ESP-NOW TX solution  
**Status:** ✅ Complete and working!
