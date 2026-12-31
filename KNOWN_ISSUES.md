# Known Issues

1. **Privileged `live-build` (`build.sh`) cannot run locally without `sudo`**:
   - Local host requires interactive password for `sudo` and runs Ubuntu 26.04 rather than Debian 13. Full `live-build` ISO remains gated on a Debian 13 root VM or GitHub Actions (`eran-2.yml`).
2. **No hardware KVM (`/dev/kvm` absent)**:
   - QEMU runs under TCG software emulation.
3. **RAM-edition feature scope**:
   - Wi-Fi GUI, Bluetooth, PipeWire audio, Firefox ESR, VLC, and `i3lock` are configured in `system/packages` for the full Debian 13 `live-build` image and omitted from the compact RAM/installer image.
4. **Host disk space (`/dev/sda2`)**:
   - Approximately 345 MiB remained after staging all three images. A full Debian installation needs additional storage for a disposable virtual disk.

## Milestone 7–9 Notes

- compact Xorg logs missing system bus and GLX warnings. The compact session is not a systemd/DBus desktop and still logs in automatically.
- The compact builder emits depmod metadata warnings and an xorriso warning for file-copy USB tools. The appended EFI partition booted in QEMU. USB writing and physical machines remain untested.
- **Resolved in Milestone 9**: The Recovery tab label clipping at `1024 × 768` and Task Manager initial `100.0%` CPU flash are resolved in the pure-C `eran-updater` and `eran-task-manager` implementations (verified in `build/ui/updater.png` and `make test-vm-offline`).
- The compact ISO stages host Ubuntu shared libraries cleanly for QEMU verification (`102 MiB`, zero Python runtime). The Debian 13 `live-build` recipe (`build.sh`) has only been staged locally (`bash tests/full-stage`); `lb build` requires Debian 13 root/CI.
- After replacing `python3` checks in `system/branding.hook.chroot`, `scripts/trixie-root`, and `.github/workflows/eran-checks.yml`, those three Debian/CI helper paths have not been executed inside a full Debian 13 `live-build` container.

## Debian live-only build

The previous SquashFS run exhausted temporary storage. The new preflight requires at least 4 GiB free under `/tmp`. The staging directory is volatile. If it disappears, reuse the verified archive cache via `make debian-live`. Do not reuse a staged root after changing the package selection. The privileged Debian installer build and physical hardware validation remain separate gates.

**Build Verified** — Both current Debian ISOs passed the GStreamer PTP capability regression check. Runtime media clock synchronization still needs hardware verification.

The ISO's graphical installer loaded local components in QEMU, and `debian_disk_vm` (`make test-debian-install`) completed an automated UEFI installation + disk-only reboot in RAM using a 10 GiB `zstd`-compressed `nbdkit` virtual disk (`virtio-scsi-pci` CD-ROM and isolated `-nic user,restrict=on,model=virtio-net-pci` because `netcfg-static` in `pool-udeb` ignores `netcfg/enable=false`). During early boot of the installed Debian disk, `fsck` logged `fsck: error 2 (No such file or directory) while executing fsck.ext4 for /dev/vda2` (exit status 8). Physical bare-metal installs, BIOS-mode Debian disk installs, and interactive graphical sessions on installed Debian remain unverified. The temporary Debian root alone uses about 2.5 GiB, and the rootless Debian preview omits the extra developer packages staged by the privileged profile.
