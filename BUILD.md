# Building Eran OS 2.0

## 1. Compact Hybrid RAM + Installable ISO (`build-eran.sh` / `Makefile`)
Built without root privileges on Ubuntu 26.04 `x86_64` hosts with `gcc` (`-std=c11 -Wall -Wextra -Werror -O2`), `make`, `curl`, `dpkg-deb`, `cpio`, `zstd`, `grub-mkrescue`, `xorriso`, `busybox-static`, and `depmod`.

```bash
make dependencies   # Fetch staged userspace packages into build/tools
make dev-deps       # Fetch C/X11/Cairo/Pango/librsvg headers into build/dev
make tools test     # Compile pure-C tools, desktop, 8 apps & run ./build/bin/test_c_apps
make iso            # Build dist/Eran-OS-2.0-Afterglow-amd64.iso + SHA256 + manifest + log
```

### Build Outputs
- `dist/Eran-OS-2.0-Afterglow-amd64.iso`
- `dist/Eran-OS-2.0-Afterglow-amd64.iso.sha256`
- `dist/Eran-OS-2.0-packages.txt`
- `dist/Eran-OS-2.0-build.log`

## 2. Full Debian 13 Live-Build ISO (`build.sh`)
Requires a privileged Debian 13 (`trixie`) `amd64` container or VM with `live-build` installed (automated in `.github/workflows/eran-2.yml`):

```bash
sudo bash build.sh
```

## Compact Image Validation

The rootless recipe bundles C11 binaries (`eran-*`), X11/Cairo/Pango/`librsvg` shared libraries, Noto Devanagari fonts, `setxkbmap`, Xorg, and matching kernel modules under `/lib/modules/7.0.0-56-generic`. Use the build log and manifest in `dist/` to inspect staged components.

- `make test` builds and executes `./build/bin/test_c_apps` (9 offscreen C UI/unit suites).
- `make test-ui` (and alias `make test-keyboard`) builds and executes `./build/bin/ui_vm` against the compact ISO in diskless BIOS QEMU using synchronous QMP input and direct `libpng16` pixel checks in `build/ui/`.
- `make test-vm-offline` builds and executes `./build/bin/verify_vm --offline` in a private temporary directory with `qemu-img` and OVMF, testing live install and UEFI/BIOS cross-reboot persistence.
- `make test-vm` additionally verifies outbound DHCP and DNS through QEMU user networking.

Manual VM launchers (`./tests/vm bios` / `./tests/vm uefi`) attach QEMU monitor stdio by default. Set `ERAN_MONITOR_SOCKET=1` to use `tests/monitor` (backed by `build/bin/eran-monitor` via `AF_UNIX` sockets).

For the Debian profile, run `bash tests/full-stage` to validate C binary staging and `.desktop` launchers (`desktop-file-utils`) without building a privileged image.

## 3. Debian 13 live-only development image

Run `make debian-live` as a normal user with private user and mount namespaces enabled, fakeroot-sysv, Debian packaging tools, and the compact build dependencies already staged. Reserve at least 4 GiB of free temporary space plus 2 GiB for packages and the ISO. Allow additional space when both directories share a filesystem. The temporary root, initramfs and compressed filesystem coexist during packaging.

`scripts/trixie-plan` checks the signed index. The C fetcher verifies the package plan and reuses cached archives. Only the verified selection enters the package mount. The Debian launcher set uses XFCE Terminal and excludes the compact disk installer. Debian staging links JPEG statically to keep the Ubuntu JPEG ABI out of the guest. Rebuild the image for JPEG security updates.

`make test-trixie` checks the image checksum and boots a diskless BIOS guest with networking disabled. Inspect `build/trixie/guest.log`, `desktop.png` and `calc.png`. A live desktop test does not establish installer, physical device or UEFI support.

For the equivalent UEFI check use `make test-trixie-uefi`. The C harness uses OVMF with a private variables file under `build/trixie/uefi/`. Run BIOS and UEFI tests sequentially on memory-constrained hosts.

## 4. Combined live and installer development image

Run `make debian-live` to prepare the current Debian stage, followed by `make debian-installer`. The second target requires the same temporary root, an internet connection for uncached Debian packages and `apt-ftparchive`. Allow several GiB of additional free space. Debian Installer and the live root share a signed archive index. The local media indexes are generated for this disc. Release signing remains separate.

- `make test-capabilities` reads the GStreamer helper's exact capability bytes, mode and owner directly from both ISO files.
- `make probe-installer` starts a diskless, offline graphical installer probe. Inspect `build/trixie/di/screen.png`. The probe accepts one entry per line from `ret`, `tab`, `up`, `down`, `esc` and `quit`. Its exit code alone does not certify installation.
- `make test-installer-live` (BIOS) or `make test-installer-live-uefi` (OVMF) boots the combined image's default live option and tests the desktop panel and Calculator.
- For the separate compact installation test, `ERAN_VM_TMPDIR` selects a scratch directory for a newly created qcow2 disk and private OVMF variables. The test never accepts a disk path.

The privileged `build.sh` profile stages `system/developer.packages` for a development toolchain including C/C++ headers, pkg-config and desktop development libraries. The rootless images use `system/packages` and include GCC and Make without this extra set.
