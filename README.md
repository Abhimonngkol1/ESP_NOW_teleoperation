# ESP32 Bilateral Teleoperation

Research code for bilateral teleoperation using ESP32 boards, ESP-NOW, and a
Linux computer for monitoring, control, and experiment analysis.

> **Hardware safety:** this project can control physical motors. Secure the
> mechanism, use appropriate current and torque limits, and verify the selected
> firmware and control settings before connecting or enabling motors.

## Repository map

| Path | Purpose |
| --- | --- |
| `esp_firmware/` | PlatformIO project for ESP32 firmware |
| `computer_monitor/python_implementation/` | Python monitoring, logging, and analysis |
| `computer_monitor/c_implementation/` | Linux C receiver and control experiments |
| `computer_monitor/scripts/` | Host setup, quick-start, and test scripts |
| `Raw_data/` | Collected raw communication data |
| `graphical_representation/` | Plotting scripts and derived figures |
| `computer_monitor/data/` | Host-side experiment output |
| `computer_monitor/archive/` | Older host-side notes and logs |
| `*_GUIDE.md`, `*_ANALYSIS.md`, etc. | Project and experiment documentation |

Build products, Python caches, local IDE state, and machine-specific shortcut
files are excluded by `.gitignore`. Research data and source files are retained.

## Getting started

### Build ESP32 firmware

Install PlatformIO Core, connect the target board, and run:

```bash
cd esp_firmware
pio run -e esp32dev
```

To upload, specify the serial port for the connected board:

```bash
pio run -e esp32dev -t upload --upload-port <serial-port>
```

The active source selection and dependencies are configured in
[`esp_firmware/platformio.ini`](esp_firmware/platformio.ini).

### Run the computer monitor

The monitor-mode receiver requires a Linux host and a Wi-Fi adapter that
supports monitor mode. Install the Python dependencies from
[`computer_monitor/docs/current/requirements.txt`](computer_monitor/docs/current/requirements.txt),
then follow the host setup and experiment steps in
[`computer_monitor/docs/current/QUICKSTART.md`](computer_monitor/docs/current/QUICKSTART.md)
and [`computer_monitor/scripts/README.md`](computer_monitor/scripts/README.md).

The main Python monitor is
[`monitor_with_metrics.py`](computer_monitor/python_implementation/core/monitor_with_metrics.py).
The C implementation and its build instructions are in
[`computer_monitor/c_implementation/README.md`](computer_monitor/c_implementation/README.md).

## Documentation

- [Hardware setup](HARDWARE_SETUP_GUIDE.md)
- [How the system works](HOW_IT_WORKS.md)
- [System architecture](SYSTEM_ARCHITECTURE_DIAGRAM.md)
- [Benchmark instructions](BENCHMARK_INSTRUCTIONS.md)
- [Metrics reference](METRICS_EXPLAINED.md)
- [Research paper framework](RESEARCH_PAPER_FRAMEWORK.md)
- [Firmware simulator notes](esp_firmware/SIMULATOR_README.md)

The repository includes additional implementation, debugging, and experiment
notes alongside the relevant code.
