"""
Packet Loss Analyzer - Diagnose where packets are being dropped

This script instruments the packet reception pipeline to identify bottlenecks:
1. ESPythoNOW callback (Scapy layer)
2. Queue insertion (Python Queue)
3. Packet processing thread (unpacking & state update)
4. Python GIL contention
5. CPU scheduling delays

Run this alongside monitor_with_metrics.py to diagnose packet loss.
"""

import time
import threading
import sys
from collections import defaultdict, deque

class PacketLossAnalyzer:
    """
    Comprehensive packet loss analysis
    Tracks packets through entire pipeline
    """
    
    def __init__(self):
        self.lock = threading.Lock()
        
        # Stage counters
        self.stage_counts = {
            'espnow_received': 0,      # Packets received by ESPythoNOW callback
            'queue_inserted': 0,        # Packets successfully queued
            'queue_dropped': 0,         # Packets dropped due to full queue
            'processed': 0,             # Packets processed by thread
            'decode_errors': 0,         # Struct unpack errors
            'validation_failed': 0,     # Failed sanity checks
        }
        
        # Timing measurements (microseconds)
        self.timing_stats = {
            'callback_duration': deque(maxlen=1000),      # Time in callback
            'queue_wait_time': deque(maxlen=1000),        # Time waiting in queue
            'processing_duration': deque(maxlen=1000),    # Time to process packet
            'inter_packet_gap': deque(maxlen=1000),       # Gap between packets
        }
        
        # Timestamps
        self.last_packet_time = {
            'espnow': 0,
            'queue': 0,
            'processed': 0,
        }
        
        # Sequence tracking (per motor)
        self.last_seq = {'motor1': -1, 'motor2': -1}
        self.seq_gaps = defaultdict(list)  # Track sequence number gaps
        
        # GIL contention tracking
        self.gil_switches = 0
        self.thread_switches = 0
        
        # Queue depth tracking
        self.queue_depths = deque(maxlen=1000)
        self.max_queue_depth = 0
        
        # Per-motor statistics
        self.motor_stats = {
            'motor1': {'received': 0, 'processed': 0, 'lost': 0},
            'motor2': {'received': 0, 'processed': 0, 'lost': 0},
        }
        
        # Don't start automatic monitoring - reports will be requested manually
        self.monitoring = False
    
    def log_espnow_received(self, from_mac):
        """Called when ESPythoNOW receives a packet"""
        with self.lock:
            now = time.perf_counter_ns() // 1000
            
            # Calculate callback duration (if we can measure it)
            if hasattr(self, '_callback_start'):
                duration = now - self._callback_start
                self.timing_stats['callback_duration'].append(duration)
            
            # Inter-packet gap
            if self.last_packet_time['espnow'] > 0:
                gap = now - self.last_packet_time['espnow']
                self.timing_stats['inter_packet_gap'].append(gap)
            
            self.stage_counts['espnow_received'] += 1
            self.last_packet_time['espnow'] = now
            
            # Track by motor (rough estimate based on MAC)
            motor = 'motor1' if 'CA:2D:E4' in from_mac.upper() else 'motor2'
            self.motor_stats[motor]['received'] += 1
    
    def log_queue_inserted(self, queue_size):
        """Called when packet is successfully queued"""
        with self.lock:
            now = time.perf_counter_ns() // 1000
            
            self.stage_counts['queue_inserted'] += 1
            self.last_packet_time['queue'] = now
            
            # Track queue depth
            self.queue_depths.append(queue_size)
            self.max_queue_depth = max(self.max_queue_depth, queue_size)
    
    def log_queue_dropped(self):
        """Called when packet is dropped due to full queue"""
        with self.lock:
            self.stage_counts['queue_dropped'] += 1
    
    def log_processing_start(self):
        """Called when processor thread starts handling a packet"""
        with self.lock:
            now = time.perf_counter_ns() // 1000
            
            # Calculate queue wait time
            if self.last_packet_time['queue'] > 0:
                wait_time = now - self.last_packet_time['queue']
                self.timing_stats['queue_wait_time'].append(wait_time)
            
            self._processing_start = now
    
    def log_processing_complete(self, motor_id, seq_num):
        """Called when packet processing completes"""
        with self.lock:
            now = time.perf_counter_ns() // 1000
            
            # Calculate processing duration
            if hasattr(self, '_processing_start'):
                duration = now - self._processing_start
                self.timing_stats['processing_duration'].append(duration)
            
            self.stage_counts['processed'] += 1
            self.last_packet_time['processed'] = now
            
            # Track sequence numbers
            motor_key = f'motor{motor_id}'
            self.motor_stats[motor_key]['processed'] += 1
            
            if self.last_seq[motor_key] >= 0:
                expected_seq = (self.last_seq[motor_key] + 1) % 256
                if seq_num != expected_seq:
                    gap = (seq_num - expected_seq) % 256
                    self.seq_gaps[motor_key].append(gap)
                    self.motor_stats[motor_key]['lost'] += gap
            
            self.last_seq[motor_key] = seq_num
    
    def log_decode_error(self):
        """Called when struct unpacking fails"""
        with self.lock:
            self.stage_counts['decode_errors'] += 1
    
    def log_validation_failed(self):
        """Called when sanity checks fail"""
        with self.lock:
            self.stage_counts['validation_failed'] += 1
    
    def _avg(self, data):
        """Safe average calculation"""
        return sum(data) / len(data) if data else 0
    
    def _max(self, data):
        """Safe max calculation"""
        return max(data) if data else 0
    
    def _min(self, data):
        """Safe min calculation"""
        return min(data) if data else 0
    
    def get_report(self):
        """Generate comprehensive diagnostic report"""
        with self.lock:
            report = []
            report.append("\n" + "="*70)
            report.append("PACKET LOSS ANALYSIS REPORT")
            report.append("="*70)
            
            # Stage-by-stage packet counts
            report.append("\n📊 PACKET FLOW THROUGH PIPELINE:")
            espnow_rx = self.stage_counts['espnow_received']
            queued = self.stage_counts['queue_inserted']
            processed = self.stage_counts['processed']
            queue_dropped = self.stage_counts['queue_dropped']
            decode_err = self.stage_counts['decode_errors']
            validation_fail = self.stage_counts['validation_failed']
            
            report.append(f"  1. ESPythoNOW received:    {espnow_rx:6d} packets")
            report.append(f"  2. Queue inserted:         {queued:6d} packets  (loss: {espnow_rx - queued})")
            report.append(f"  3. Processed:              {processed:6d} packets  (loss: {queued - processed})")
            report.append(f"     • Queue dropped:        {queue_dropped:6d} packets")
            report.append(f"     • Decode errors:        {decode_err:6d} packets")
            report.append(f"     • Validation failed:    {validation_fail:6d} packets")
            
            total_loss = espnow_rx - processed
            loss_pct = (total_loss / espnow_rx * 100) if espnow_rx > 0 else 0
            report.append(f"\n  📉 TOTAL PACKET LOSS: {total_loss} packets ({loss_pct:.2f}%)")
            
            # Per-motor statistics
            report.append("\n📡 PER-MOTOR STATISTICS:")
            for motor in ['motor1', 'motor2']:
                stats = self.motor_stats[motor]
                m_loss = stats['received'] - stats['processed']
                m_loss_pct = (m_loss / stats['received'] * 100) if stats['received'] > 0 else 0
                seq_loss = stats['lost']
                report.append(f"  {motor.upper()}:")
                report.append(f"    Received:  {stats['received']:6d}")
                report.append(f"    Processed: {stats['processed']:6d}")
                report.append(f"    Pipeline loss: {m_loss:6d} ({m_loss_pct:.2f}%)")
                report.append(f"    Seq # gaps: {seq_loss:6d} (air loss or ESP32 send issues)")
            
            # Timing analysis
            report.append("\n⏱️  TIMING ANALYSIS (microseconds):")
            
            if self.timing_stats['callback_duration']:
                cb = self.timing_stats['callback_duration']
                report.append(f"  Callback duration:     avg={self._avg(cb):7.1f}  max={self._max(cb):7.1f}  min={self._min(cb):7.1f}")
            
            if self.timing_stats['inter_packet_gap']:
                gap = self.timing_stats['inter_packet_gap']
                report.append(f"  Inter-packet gap:      avg={self._avg(gap):7.1f}  max={self._max(gap):7.1f}  min={self._min(gap):7.1f}")
                expected_gap = 25000  # 2 motors @ 20Hz = ~25ms average gap
                avg_gap = self._avg(gap)
                if avg_gap < expected_gap * 0.5:
                    report.append(f"    ⚠️  Packets arriving too fast! Expected ~{expected_gap}us, got {avg_gap:.0f}us")
            
            if self.timing_stats['queue_wait_time']:
                wait = self.timing_stats['queue_wait_time']
                report.append(f"  Queue wait time:       avg={self._avg(wait):7.1f}  max={self._max(wait):7.1f}  min={self._min(wait):7.1f}")
                avg_wait = self._avg(wait)
                if avg_wait > 5000:
                    report.append(f"    ⚠️  Queue wait time HIGH! Processing thread is slow.")
            
            if self.timing_stats['processing_duration']:
                proc = self.timing_stats['processing_duration']
                report.append(f"  Processing duration:   avg={self._avg(proc):7.1f}  max={self._max(proc):7.1f}  min={self._min(proc):7.1f}")
                avg_proc = self._avg(proc)
                if avg_proc > 1000:
                    report.append(f"    ⚠️  Processing too slow! Each packet takes {avg_proc:.0f}us")
            
            # Queue depth analysis
            if self.queue_depths:
                avg_depth = self._avg(self.queue_depths)
                report.append(f"\n📦 QUEUE DEPTH:")
                report.append(f"  Average: {avg_depth:.1f}")
                report.append(f"  Maximum: {self.max_queue_depth}")
                if avg_depth > 100:
                    report.append(f"    ⚠️  Queue building up! Processing can't keep up with arrival rate.")
            
            # Bottleneck diagnosis
            report.append("\n🔍 BOTTLENECK DIAGNOSIS:")
            
            if queue_dropped > 0:
                report.append(f"  ❌ CRITICAL: Queue overflow ({queue_dropped} packets dropped)")
                report.append(f"     Solution: Increase queue size or reduce packet rate")
            
            if self.timing_stats['queue_wait_time']:
                avg_wait = self._avg(self.timing_stats['queue_wait_time'])
                if avg_wait > 5000:
                    report.append(f"  ⚠️  Processing thread is slow (avg wait: {avg_wait:.0f}us)")
                    report.append(f"     Solution: Optimize packet_processor_thread code")
            
            if self.timing_stats['processing_duration']:
                avg_proc = self._avg(self.timing_stats['processing_duration'])
                if avg_proc > 1000:
                    report.append(f"  ⚠️  Per-packet processing too slow ({avg_proc:.0f}us)")
                    report.append(f"     Solution: Reduce computational complexity in processing")
            
            if self.timing_stats['callback_duration']:
                avg_cb = self._avg(self.timing_stats['callback_duration'])
                if avg_cb > 500:
                    report.append(f"  ⚠️  Callback duration too high ({avg_cb:.0f}us)")
                    report.append(f"     Solution: Move more work out of callback to processor thread")
            
            # Recommendations
            report.append("\n💡 OPTIMIZATION RECOMMENDATIONS:")
            
            total_processing = self._avg(self.timing_stats['processing_duration']) if self.timing_stats['processing_duration'] else 0
            packet_rate = 40  # 2 motors @ 20Hz
            processing_capacity = 1_000_000 / total_processing if total_processing > 0 else float('inf')
            
            if processing_capacity < packet_rate * 1.5:
                report.append(f"  • Processing capacity: {processing_capacity:.0f} pkt/s, need: {packet_rate} pkt/s")
                report.append(f"  • CPU utilization: {(packet_rate / processing_capacity * 100):.0f}%")
                report.append(f"  • BOTTLENECK: Processing thread is at capacity!")
                report.append(f"    → Optimize Python code (use NumPy, reduce allocations)")
                report.append(f"    → Run with sudo for real-time priority")
                report.append(f"    → Consider C extension for critical path")
            
            if loss_pct > 5:
                report.append(f"  • High packet loss: {loss_pct:.1f}%")
                report.append(f"    → Check WiFi interference (use 'iw dev wlan0 scan')")
                report.append(f"    → Verify ESP32 transmission rate (should be 20Hz)")
                report.append(f"    → Monitor system load ('top' or 'htop')")
            
            report.append("\n" + "="*70)
            
            return "\n".join(report)
    
    def _monitor_loop(self):
        """Background monitoring thread - prints periodic reports"""
        while self.monitoring:
            time.sleep(5.0)  # Print report every 5 seconds
            print(self.get_report())
    
    def stop(self):
        """Stop monitoring"""
        self.monitoring = False


# Global analyzer instance
analyzer = PacketLossAnalyzer()


# Instrumentation functions (called from monitor_with_metrics.py)
def log_espnow_received(from_mac):
    analyzer.log_espnow_received(from_mac)

def log_queue_inserted(queue_size):
    analyzer.log_queue_inserted(queue_size)

def log_queue_dropped():
    analyzer.log_queue_dropped()

def log_processing_start():
    analyzer.log_processing_start()

def log_processing_complete(motor_id, seq_num):
    analyzer.log_processing_complete(motor_id, seq_num)

def log_decode_error():
    analyzer.log_decode_error()

def log_validation_failed():
    analyzer.log_validation_failed()

def get_report():
    return analyzer.get_report()

def stop():
    analyzer.stop()


if __name__ == '__main__':
    print("Packet Loss Analyzer - Testing")
    
    # Simulate packet flow
    print("\n🧪 Simulating packet flow...")
    
    for i in range(100):
        analyzer.log_espnow_received('A8:42:E3:CA:2D:E4')
        analyzer.log_queue_inserted(i % 50)
        analyzer.log_processing_start()
        time.sleep(0.0001)  # Simulate processing
        analyzer.log_processing_complete(1, i % 256)
    
    for i in range(100):
        analyzer.log_espnow_received('AC:67:B2:2A:7A:40')
        analyzer.log_queue_inserted((i + 25) % 50)
        analyzer.log_processing_start()
        time.sleep(0.0001)
        analyzer.log_processing_complete(2, i % 256)
    
    # Print report
    time.sleep(0.1)
    print(analyzer.get_report())
    
    analyzer.stop()
