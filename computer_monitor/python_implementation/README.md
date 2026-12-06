# Python Implementation

Python-based control system for development, testing, and research.

## Directories

- `core/` - Core monitoring and control modules
- `utilities/` - Analysis and comparison tools  
- `tests/` - Test and diagnostic scripts

## Usage

```bash
# Core monitor
sudo python3 core/monitor_with_metrics.py

# Fast monitor (uses C library)
sudo python3 core/monitor_fast_c.py wlp1s0

# Research logging
sudo bash ../scripts/START_RESEARCH_LOGGING.sh
```

## Tools

- `utilities/analyze_bilateral_logs.py` - Log analysis
- `utilities/compare_performance.py` - Performance comparison
- `tests/diagnose_espnow_packets.py` - Packet diagnostics
