#!/usr/bin/env python3
"""
Integration Module: Connect monitor_with_metrics.py to ResearchDataLogger

This bridges the real-time control system with the research data logging system.
Minimal performance impact, runs in separate thread.
"""

from research_data_logger import ResearchDataLogger, ExperimentConfig, DataPoint
import time
from queue import Queue, Empty
import threading

class MonitorLoggerBridge:
    """
    Bridge between monitor_with_metrics.py and ResearchDataLogger
    Runs logging in separate thread to avoid impacting real-time control
    """
    
    def __init__(self, config: ExperimentConfig):
        self.logger = ResearchDataLogger(config)
        self.log_queue = Queue(maxsize=10000)
        self.running = False
        self.thread = None
        
    def start(self):
        """Start the logging thread"""
        self.logger.start_experiment()
        self.running = True
        self.thread = threading.Thread(target=self._logging_worker, daemon=True, name="DataLogger")
        self.thread.start()
        print("✅ Research data logger started")
    
    def stop(self):
        """Stop logging and save data"""
        self.running = False
        if self.thread:
            self.thread.join(timeout=5.0)
        
        print("\\n📊 Finalizing experiment data...")
        exp_dir = self.logger.save_data()
        self.logger.generate_plots(exp_dir)
        print(f"\\n✅ Research data saved to: {exp_dir}")
        return exp_dir
    
    def log_data_point(self, timestamp_us, motor_states, cmd_torques):
        """
        Non-blocking log of control data
        Called from main control loop
        """
        try:
            # Check if filtered values are available (Kalman filtering enabled)
            m1_pos_filt = motor_states['motor1'].get('position_filtered')
            m1_vel_filt = motor_states['motor1'].get('velocity_filtered')
            m2_pos_filt = motor_states['motor2'].get('position_filtered')
            m2_vel_filt = motor_states['motor2'].get('velocity_filtered')
            
            dp = DataPoint(
                timestamp_us=timestamp_us,
                motor1_pos=motor_states['motor1']['position'],
                motor1_vel=motor_states['motor1']['velocity'],
                motor1_torque=motor_states['motor1']['torque'],
                motor2_pos=motor_states['motor2']['position'],
                motor2_vel=motor_states['motor2']['velocity'],
                motor2_torque=motor_states['motor2']['torque'],
                cmd_torque1=cmd_torques['motor1'],
                cmd_torque2=cmd_torques['motor2'],
                position_error=abs(motor_states['motor1']['position'] - motor_states['motor2']['position']),
                velocity_error=abs(motor_states['motor1']['velocity'] - motor_states['motor2']['velocity']),
                motor1_pos_filtered=m1_pos_filt,
                motor1_vel_filtered=m1_vel_filt,
                motor2_pos_filtered=m2_pos_filt,
                motor2_vel_filtered=m2_vel_filt
            )
            self.log_queue.put_nowait(('datapoint', dp))
        except:
            pass  # Queue full, skip this sample
    
    def log_packet_rx(self, motor_id, timestamp_us):
        """Log packet reception (non-blocking)"""
        try:
            self.log_queue.put_nowait(('packet_rx', (motor_id, timestamp_us)))
        except:
            pass
    
    def log_saturation(self, timestamp_us, motor_id, velocity):
        """Log saturation event (non-blocking)"""
        try:
            self.log_queue.put_nowait(('saturation', (timestamp_us, motor_id, velocity)))
        except:
            pass
    
    def _logging_worker(self):
        """Background thread that processes logging queue"""
        while self.running:
            try:
                msg_type, data = self.log_queue.get(timeout=0.1)
                
                if msg_type == 'datapoint':
                    self.logger.log_data_point(data)
                elif msg_type == 'packet_rx':
                    motor_id, timestamp = data
                    self.logger.log_packet_reception(motor_id, timestamp)
                elif msg_type == 'saturation':
                    timestamp, motor_id, velocity = data
                    self.logger.log_saturation_event(timestamp, motor_id, velocity)
                    
            except Empty:
                continue
            except Exception as e:
                print(f"Logger error: {e}")
                continue

# Example integration snippet for monitor_with_metrics.py:
"""
# At the top of monitor_with_metrics.py:
from monitor_logger_bridge import MonitorLoggerBridge, ExperimentConfig

# In main():
# Create experiment configuration
exp_config = ExperimentConfig(
    name="bilateral_test_run",
    duration_seconds=60.0,
    kp=KP,
    kd=KD,
    damping=DAMPING,
    torque_clamp=2.0,
    description="Testing bilateral teleoperation with balanced gains"
)

# Start data logger
data_logger = MonitorLoggerBridge(exp_config)
data_logger.start()

# In packet_processor_thread() after updating motor_states:
data_logger.log_packet_rx(motor_id, timestamp)
if abs(velocity) > 40.0:
    data_logger.log_saturation(timestamp, motor_id, velocity)

# In control_loop_thread() after calculating torques:
data_logger.log_data_point(
    current_time,
    motor_states,
    {'motor1': torque1, 'motor2': torque2}
)

# In main() KeyboardInterrupt handler:
data_logger.stop()
"""
