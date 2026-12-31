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
