# Known Issues

1. **Privileged `live-build` (`build.sh`) cannot run locally without `sudo`**:
   - Local host requires interactive password for `sudo` and runs Ubuntu 26.04 rather than Debian 13. Full `live-build` ISO remains gated on a Debian 13 root VM or GitHub Actions (`eran-2.yml`).
2. **No hardware KVM (`/dev/kvm` absent)**:
   - QEMU runs under TCG software emulation.
3. **RAM-edition feature scope**:
   - Wi-Fi GUI, Bluetooth, PipeWire audio, Firefox ESR, VLC, and `i3lock` are configured in `system/packages` for the full Debian 13 `live-build` image and omitted from the compact RAM/installer image.
4. **Host disk space (`/dev/sda2`)**:
   - ~2.1 GiB free; keep `build/disk.qcow2` and temporary VM captures cleaned after tests.

## Milestone 7–9 Notes

- Compact Xorg logs a missing system bus warning. The compact session is not a systemd/DBus desktop and still logs in automatically.
- The compact builder emits depmod metadata warnings and an xorriso warning for file-copy USB tools. The appended EFI partition booted in QEMU. USB writing and physical machines remain untested.
- **Resolved in Milestone 9**: The Recovery tab label clipping at `1024 × 768` and Task Manager initial `100.0%` CPU flash are resolved in the pure-C `eran-updater` and `eran-task-manager` implementations (verified in `build/ui/updater.png` and `make test-vm-offline`).
- The compact ISO stages host Ubuntu shared libraries cleanly for QEMU verification (`102 MiB`, zero Python runtime). The Debian 13 `live-build` recipe (`build.sh`) has only been staged locally (`bash tests/full-stage`); `lb build` requires Debian 13 root/CI.
- After replacing `python3` checks in `system/branding.hook.chroot`, `scripts/trixie-root`, and `.github/workflows/eran-checks.yml`, those three Debian/CI helper paths have not been executed inside a full Debian 13 `live-build` container.
