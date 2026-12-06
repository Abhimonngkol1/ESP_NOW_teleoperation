# Quick Organization Commands

## Preview (Safe - No Changes)
```bash
bash preview_organization.sh
```

## Make Backup (Recommended)
```bash
cp -r /mnt/hgfs/bilateral_teleop/computer_monitor ~/backup_monitor_$(date +%Y%m%d_%H%M%S)
```

## Run Organization
```bash
bash organize_workspace.sh
```

## After Organization - Test Everything Works
```bash
# Test system
bash test_system.sh

# Test C receiver
sudo ./espnow_receiver wlp1s0

# Test full bilateral control
sudo ./bilateral_teleop_full_c wlp1s0

# Test Python monitor
sudo python3 monitor_with_metrics.py
```

## Undo (If You Made Backup)
```bash
rm -rf /mnt/hgfs/bilateral_teleop/computer_monitor
cp -r ~/backup_monitor_YYYYMMDD_HHMMSS /mnt/hgfs/bilateral_teleop/computer_monitor
```

---

**For full details**: See `ORGANIZATION_GUIDE.md`
