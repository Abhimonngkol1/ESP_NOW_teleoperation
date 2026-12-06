# C Implementation

High-performance C-based bilateral teleoperation control system.

## Files

- `bilateral_teleop_full_c.c` - Main implementation (1300+ lines)
- `bilateral_teleop_full_c` - Compiled binary
- `espnow_receiver.c` - Packet receiver test utility
- `espnow_receiver` - Compiled receiver
- `espnow_fast.c` - Fast receiver shared library
- `libespnow_fast.so` - Compiled shared library

## Building

```bash
make                          # Build all
make bilateral_teleop_full_c  # Build main binary
make espnow_receiver          # Build test receiver
make clean                    # Clean build files
```

## Documentation

See `docs/` directory for detailed documentation.
