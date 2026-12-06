# DEADLOCK BUG FOUND! 🎯

## Problem
The `bilateral_teleop_full_cv1.c` (and `bilateral_teleop_full_c.c`) stopped receiving packets after working fine 2 days ago, even though:
- ✅ Python `monitor_with_metrics.py` works fine
- ✅ C `espnow_receiver.c` works fine  
- ❌ C `bilateral_teleop_full_c` receives 1-2 packets then stops

## Root Cause: MUTEX DEADLOCK

### The Deadlock Scenario

**Control Thread** (in `control_thread_func`):
```c
pthread_mutex_lock(&motor1_mutex);      // 1. Lock motor1
pthread_mutex_lock(&motor2_mutex);      // 2. Lock motor2
// ... do work ...
pthread_mutex_unlock(&motor2_mutex);
pthread_mutex_unlock(&motor1_mutex);
```

**RX Thread** (in `process_motor_packet`):
```c
pthread_mutex_lock(mutex);              // 1. Lock motor1 OR motor2
pthread_mutex_lock(&stats_mutex);       // 2. Lock stats WHILE HOLDING motor!
// ... RTT calculation ...
pthread_mutex_unlock(&stats_mutex);
// ... more work with motor mutex held ...
pthread_mutex_unlock(mutex);
```

### Deadlock Timeline:
```
T0: Control thread locks motor1_mutex
T1: RX thread tries to lock motor1_mutex → BLOCKS (waiting for control)
T2: Control thread locks motor2_mutex
T3: Control thread tries to lock stats_mutex
T4: Another packet arrives, RX wakes up, locks stats_mutex
T5: RX thread now waiting for motor1_mutex (held by control)
T6: Control thread waiting for stats_mutex (held by RX)
T7: 💀 DEADLOCK! Both threads stuck forever!
```

After this deadlock:
- RX thread is stuck → no more packets processed
- Control thread is stuck → no more commands sent
- Program appears to "stop receiving packets"

## Why It Worked 2 Days Ago
The deadlock is a **RACE CONDITION** - it only happens when:
- Packets arrive at specific timing relative to control loop
- The mutex lock order creates a circular dependency
- This is **timing-dependent** and can work for days, then suddenly fail

## The Fix

**Option 1: Remove nested locking** (RECOMMENDED)
```c
void process_motor_packet(MotorData *md, MotorState *state, uint8_t *src_mac, double current_time) {
    // Calculate RTT BEFORE locking anything
    double rtt_ms = 0;
    int have_rtt = 0;
    
    // Lock stats briefly, release immediately
    pthread_mutex_lock(&stats_mutex);
    double last_cmd_time = (state->motor_id == MOTOR_ID_1) ? stats.last_command_time_m1 : stats.last_command_time_m2;
    if (last_cmd_time > 0) {
        rtt_ms = (current_time - last_cmd_time) * 1000.0;
        if (rtt_ms > 0 && rtt_ms < 100.0) {
            have_rtt = 1;
        }
    }
    pthread_mutex_unlock(&stats_mutex);
    
    // Now lock motor mutex
    pthread_mutex_lock(mutex);
    
    // Update motor data...
    // ...
    
    pthread_mutex_unlock(mutex);
    
    // Update stats AFTER releasing motor mutex
    if (have_rtt) {
        pthread_mutex_lock(&stats_mutex);
        stats.rtt_sum_ms += rtt_ms;
        stats.rtt_count++;
        // ...
        pthread_mutex_unlock(&stats_mutex);
    }
}
```

**Option 2: Always lock in same order**
Establish a global lock order: stats → motor1 → motor2
But this is complex and error-prone.

## Why espnow_receiver.c Works
It has **NO nested mutexes** - it doesn't even use mutexes! It's single-threaded.

## Why Python Works  
Python's GIL (Global Interpreter Lock) prevents this type of deadlock.

## Solution
Fix the nested mutex locking in `process_motor_packet()`.
