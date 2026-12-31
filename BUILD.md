# Building Eran OS 2.0

## 1. Compact Hybrid RAM + Installable ISO (`build-eran.sh` / `Makefile`)
Developed without root privileges on Ubuntu 26.04 x86_64 hosts with `cpio`, `zstd`, `grub-mkrescue`, `xorriso`, `busybox-static`, `gcc`, `depmod`, and `python3`.

```bash
cd Eran-OS-2.0
make dependencies   # Fetch staged userspace packages into build/tools (if not already present)
make test           # Run offscreen PyQt5 test suites (test.py + tests/test_apps.py)
make iso            # Build dist/Eran-OS-2.0-Afterglow-amd64.iso + SHA256 + manifest + log
```

### Build Outputs
- `dist/Eran-OS-2.0-Afterglow-amd64.iso`
- `dist/Eran-OS-2.0-Afterglow-amd64.iso.sha256`
- `dist/Eran-OS-2.0-packages.txt`
- `dist/Eran-OS-2.0-build.log`

## 2. Full Debian 13 Live-Build ISO (`build.sh`)
Requires a privileged Debian 13 (`trixie`) `amd64` container or VM with `live-build` installed (automated in `../.github/workflows/eran-2.yml`):

```bash
sudo bash build.sh
```

## Compact image validation

The current rootless recipe depends on the Ubuntu 26.04 host libraries, matching modules under `/lib/modules/7.0.0-56-generic`, Python 3.14, Noto Devanagari fonts, setxkbmap, Xorg, Qt 5 and staged packages. Use the full build log and manifest to troubleshoot missing dependencies. Other host releases have not been verified.

- `make test-ui` uses QEMU, Pillow and the existing compact ISO. It boots with no hard disk or network. It drives a virtual USB tablet and keyboard via QMP standard input. See `build/ui/` for the guest serial log and frames.
- `make test-vm-offline` runs the installation and persistence tests in a private temporary directory. It requires qemu-img and OVMF. It never reuses an existing virtual disk.
- `make test-vm` additionally requires outbound DNS through QEMU user networking.

Run the VM targets separately if memory is limited. Rebuild before testing source changes. Review the latest screenshot on failure. Reference patches in `tests/markers` come from the 1024 by 768 BIOS guest. When changing fonts, styles or translations, verify any visual differences manually before replacing a baseline.

Run `make test-keyboard` for a separate diskless BIOS test of Hindi and English typing. After both UI tests, `python3 tests/check_frames.py` verifies the recorded frames against the small reference fragments, including negative checks before each interaction. The manual VM launchers use monitor standard input by default. Set `ERAN_MONITOR_SOCKET=1` to use `tests/monitor` where Unix listener sockets are supported.

For the Debian profile use `bash tests/full-stage` to validate native launchers without building a privileged image. This requires desktop-file-utils. The compact installer and Ubuntu-specific mirror tool are excluded from the Debian profile.
