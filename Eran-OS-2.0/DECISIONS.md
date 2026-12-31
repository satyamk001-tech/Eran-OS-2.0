# Architecture & Engineering Decisions

1. **Dual Build Strategy (`build-eran.sh` + `build.sh`)**:
   - `build.sh` targets full Debian 13 (`trixie`) `live-build` ISO generation in a privileged Debian 13 VM or GitHub Actions container (`.github/workflows/eran-2.yml`).
   - `build-eran.sh` constructs an unprivileged, reproducible, fast-booting RAM-edition hybrid BIOS+UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`) from Ubuntu `linux-image-7.0.0-56-generic`, BusyBox static, Xorg/JWM/PyQt5 staged in `build/tools`, and the Eran Desktop Environment. This allows full build-and-boot verification in QEMU inside unprivileged environments without `sudo`.
2. **Modular Kernel Support inside Initramfs**:
   - Rather than copying all ~100+ MB of kernel modules into the RAM initramfs, `scripts/desktop` selectively copies and decompresses essential storage, input, filesystem, and network modules and generates `modules.dep` with `depmod` so `modprobe` works cleanly while keeping the ISO compact (~125–150 MB).
3. **Real System Data Only for Applications**:
   - Eran applications (`eran-files`, `eran-task-manager`, `eran-device-manager`, `eran-settings`) must query Linux `/proc`, `/sys`, `/etc`, `shutil.disk_usage`, `xprop`, `wmctrl`, and standard system binaries directly.

## Milestone 7

- Reuse the existing Eran Files editor and save handling for the Text Editor launcher.
- Keep English available alongside Hindi through the XKB group toggle. Validate layout changes before saving the preference.
- Use QMP on standard I/O, scoped named pipes and private OVMF variables in tests. The managed workspace blocks binding local monitor sockets and writing UEFI snapshots under /var/tmp.
- Compare reviewed text fragments from the actual guest at arbitrary screen locations. This tolerates JWM placement changes. UI tests are specific to the current guest fonts and language.
- Refuse active targets instead of attempting to unmount them. The automated test harness owns a fresh disposable disk. A CLI device name alone cannot establish that media is disposable.
