# Known Issues

1. **Privileged `live-build` (`build.sh`) cannot run locally without `sudo`**:
   - Local host requires interactive password for `sudo` and runs Ubuntu 26.04 rather than Debian 13. Full `live-build` ISO remains gated on a Debian 13 root VM or GitHub Actions (`eran-2.yml`).
2. **No hardware KVM (`/dev/kvm` absent)**:
   - QEMU runs under TCG software emulation.
3. **RAM-edition feature scope**:
   - Wi-Fi GUI, Bluetooth, PipeWire audio, Firefox ESR, VLC, and `i3lock` are configured in `system/packages` for the full Debian 13 `live-build` image and omitted from the compact RAM/installer image.
4. **Host disk space (`/dev/sda2`)**:
   - ~2.2 GiB free; keep `build/disk.qcow2` cleaned after VM tests.

## Milestone 7

- Compact Xorg logs a missing system bus warning. The compact session is not a systemd/DBus desktop and still logs in automatically.
- The compact builder emits depmod metadata warnings and an xorriso warning for file-copy USB tools. The appended EFI partition booted in QEMU. USB writing and physical machines remain untested.
- The recovery tab label clips at 1024 × 768. The control opened correctly. Some fixed-delay captures can show a title bar before rendering finishes.
- The compact ISO requires a matching Ubuntu host library layout. The Debian recipe has only been staged locally. This Ubuntu workspace has no privileged Debian builder, live-build, Docker, or KVM, and about 2 GiB free.
