# Eran OS 2.0 · Afterglow

**Eran OS 2.0 ("Afterglow")** is an `x86_64` Linux-based desktop operating system distribution featuring the custom **Eran Desktop Environment (EDE)** built with PyQt5 over Xorg and JWM, complete with a hybrid BIOS + UEFI bootable live ISO, a dual-firmware GPT disk installer, and a suite of built-in system applications.

> [!WARNING]
> **Development Image Notice:** Use this image only in a disposable virtual machine with a dedicated empty virtual disk. The installer overwrites the selected target disk, and the compact RAM edition has no authenticated desktop login or production update service. See [INSTALL.md](INSTALL.md) and [SECURITY.md](SECURITY.md).

---

## Screenshots

| Desktop & App Launcher | Settings & Customization | Street Pop Icon Pack |
|---|---|---|
| ![Eran OS Desktop](Eran-Desktop.png) | ![Eran OS Settings](Eran-Settings.png) | ![Street Pop Icons](Eran-StreetPop.png) |

---

## Architecture Overview

Eran OS 2.0 is organized into five system layers (see [ARCHITECTURE.md](ARCHITECTURE.md) and [DECISIONS.md](DECISIONS.md)):

1. **Boot & Firmware (`boot/grub.cfg`, `scripts/efi`, `scripts/bios-disk.cfg`)**
   - Hybrid ISO supporting both **Legacy BIOS** (`grub-mkrescue` + `i386-pc`) and **UEFI** (`BOOTX64.EFI` standalone GRUB).
   - Installed GPT disks boot via a 1 MiB BIOS Boot partition and a 64 MiB FAT32 EFI System Partition (`/EFI/BOOT/BOOTX64.EFI`, `/boot/eran-disk.cfg`, `/boot/eran`, `/boot/initrd.zst`).
2. **Kernel & Initramfs (`kernel/`, `initramfs/`, `scripts/desktop`)**
   - Uses Linux `7.0.0-56-generic` (`x86_64`) in the compact edition, plus a full Debian 13 (`trixie`) `live-build` recipe in `build.sh`.
   - `initramfs/init` boots the live RAM edition, loads storage, HID, filesystem, and network modules via `depmod`/`modprobe`, brings up loopback and DHCP (`udhcpc`), and launches EDE.
   - `initramfs/init-disk` boots installed systems, locates `LABEL=ERAN_ROOT` via `blkid`, mounts `ext4`, and executes `switch_root` to `/sbin/init` (`initramfs/init-installed`).
3. **Display & Session (`system/start-ede`, `system/jwm.xml`, `system/eran-session`)**
   - Xorg (`fbdev` over `simpledrm`), `evdev` keyboard/pointer drivers, `jwm` window manager, and `eran.py --eran-session`.
   - Supports bilingual **English + Hindi (InScript)** keyboard layout switching via **Alt+Shift** with Noto Devanagari fonts.
4. **Eran Desktop Environment (`desktop/eran.py`, `desktop/assets/`)**
   - Single-process PyQt5 shell owning the wallpaper engine, top bar, customizable dock, window switcher (`wmctrl`), app launcher (`Gio.AppInfo`), global command palette (`Ctrl+K` / `Super+Space`), focus timer (`Ctrl+Shift+F`), quick notes (`Ctrl+Shift+N`), calendar, quick settings, and system/appearance settings (`QSettings`, `xrandr` display switching, Street Pop SVG icon theme).
5. **Built-in System Applications (`desktop/files.py`, `applications/`)**
   - All system applications read real Linux interfaces (`/proc`, `/sys`, `/etc`, `shutil.disk_usage`, `xprop`, `wmctrl`, `ip`, `blkid`) rather than mocked data.

---

## Built-in Applications

| Application | Path | Purpose | Status |
|---|---|---|---|
| **Eran Files & Text Editor** | `desktop/files.py` | File manager, **This PC** (live block devices & mounts), **Eran Trash** (`.trashinfo` move/restore/empty), file operations, integrated UTF-8 text editor | VM Tested |
| **Eran Task Manager** | `applications/eran-task-manager/task_manager.py` | Live `/proc` CPU, RAM, swap, network I/O monitor & process management (`SIGTERM`/`SIGKILL`) | VM Tested |
| **Eran Device Manager** | `applications/eran-device-manager/device_manager.py` | Live `/sys` & `/proc` hardware inventory (System/DMI, PCI, USB, Storage, Network, Display/Input, Kernel Modules) + report export | VM Tested |
| **Eran Calculator** | `applications/eran-calculator/calculator.py` | Standard & scientific calculator with safe AST evaluation | VM Tested |
| **Eran Photos** | `applications/eran-photos/photos.py` | Image viewer with zoom, rotation, folder cycling, and wallpaper setter | VM Tested |
| **Eran Assistant** | `applications/eran-ai/eran_ai.py` | Offline system-aware assistant querying live `/proc`, `/sys`, and `ip` state + app launcher | VM Tested |
| **Eran Updater & Recovery** | `applications/eran-updater/updater.py` | Package manifest viewer (`/etc/eran-packages.txt`), HTTPS mirror check, user folder repair, config reset, and support bundle export | VM Tested |
| **Eran OS Installer** | `applications/eran-installer/installer.py` | Graphical & `--auto` GPT + UEFI + Legacy BIOS + `ext4` disk installer | VM Tested |
| **Eran Terminal** | `system/packages` / wrapper | Configured `xterm` terminal wrapper (`Ctrl+Alt+T`) | VM Tested |

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Super+Space` / `Ctrl+K` | Open global Command Palette |
| `Super+A` | Open Applications Launcher |
| `Ctrl+Alt+T` | Launch Eran Terminal |
| `Ctrl+Shift+F` | Toggle Focus Timer |
| `Ctrl+Shift+N` | Toggle Quick Notes |
| `Alt+Shift` | Switch keyboard layout (when **English + Hindi (InScript)** is enabled in **Settings → Keyboard**) |
| `Alt+Tab` | Switch between open windows |

---

## Quick Start

### Prerequisites (Compact ISO Build)
Rootless builds (`build-eran.sh`) target an Ubuntu 26.04 `x86_64` host with:
- `python3`, `gcc`, `cpio`, `zstd`, `grub-mkrescue`, `xorriso`, `busybox-static`, `depmod`, `desktop-file-utils`
- Matching kernel modules under `/lib/modules/7.0.0-56-generic`
- Optional for VM tests: `qemu-system-x86_64`, `qemu-img`, OVMF UEFI firmware, and Python `Pillow`

### Build & Test Commands

```bash
# 1. Fetch staged userspace .deb dependencies into build/tools (if not already present)
make dependencies

# 2. Validate shell, Python, GRUB, and C sources
make check-source desktop applications

# 3. Run offscreen unit & PyQt5 UI test suites (test.py + tests/test_apps.py + tests/test_guards.py)
make test

# 4. Build the compact hybrid BIOS + UEFI ISO + SHA256 checksum
make iso

# 5. Boot the ISO interactively in QEMU
make run        # Legacy BIOS (SeaBIOS)
make run-uefi   # UEFI (OVMF)
```

Build outputs are written to `dist/`:
- `dist/Eran-OS-2.0-Afterglow-amd64.iso`
- `dist/Eran-OS-2.0-Afterglow-amd64.iso.sha256`
- `dist/Eran-OS-2.0-packages.txt`
- `dist/Eran-OS-2.0-build.log`

---

## Automated Verification & CI

### Local VM Test Targets
```bash
make test-ui          # Diskless BIOS QEMU test driving mouse/keyboard via QMP + frame checks
make test-keyboard    # Diskless BIOS QEMU test for English + Hindi (InScript) typing
make test-vm-offline  # Offline QEMU UEFI/BIOS virtual disk install + cross-reboot persistence
make test-vm          # Full 4-VM QEMU suite including DHCP/DNS + install + persistence
```

### GitHub Actions Workflows
- [`.github/workflows/eran-checks.yml`](.github/workflows/eran-checks.yml) — Runs source validation (`make check-source desktop applications`), offscreen tests (`make test`), and Debian desktop launcher staging checks (`bash tests/full-stage`) on pushes and pull requests.
- [`.github/workflows/eran-2.yml`](.github/workflows/eran-2.yml) — Manual (`workflow_dispatch`) Debian 13 (`trixie`) container `live-build` workflow (`build.sh`) + `vm-check.sh` boot screenshot capture.

For detailed verification logs, see [TEST_RESULTS.md](TEST_RESULTS.md) and `documentation/milestone-7/`.

---

## Two Build Editions

| Feature | Compact RAM + Installer Edition (`build-eran.sh`) | Full Debian 13 Live-Build (`build.sh`) |
|---|---|---|
| **Privileges required** | Rootless (`make iso`) | Requires `sudo` / root in Debian 13 (`trixie`) container or VM |
| **Firmware support** | Hybrid Legacy BIOS + UEFI (`grub-mkrescue` + `BOOTX64.EFI`) | Hybrid BIOS + UEFI (`live-build` / `isolinux` + GRUB EFI) |
| **Desktop & Core Apps** | EDE (`PyQt5`), Files, Editor, Task Manager, Device Manager, Calculator, Photos, Assistant, Updater, Installer, Terminal | EDE + full Debian package set (`system/packages`: Firefox ESR, VLC, PipeWire, NetworkManager, Bluetooth, `i3lock`, Synaptic) |
| **Status** | **Build Verified & VM Tested** (QEMU BIOS & UEFI) | `build.sh stage` / `tests/full-stage` verified; full `lb build` targeted for CI ([`eran-2.yml`](.github/workflows/eran-2.yml)) |

---

## Repository Structure

```text
.
├── .github/workflows/    # CI workflows (source checks & Debian 13 live-build)
├── applications/         # Built-in system apps (AI, Calculator, Device/Task Manager, Installer, Photos, Updater)
├── boot/                 # GRUB configurations for live and installed targets
├── demo/                 # Icon/theme preview gallery tools
├── desktop/              # EDE shell (eran.py), Eran Files (files.py), Street Pop SVG icons & QSS theme
├── documentation/        # Upstream CI notes, requirements spec, and Milestone 7 test evidence
├── initramfs/            # Early-boot live init, disk stage-1 init, and installed /sbin/init
├── kernel/               # Kernel version and package hash configuration
├── native/               # Native C engine (liberan_native.so + eran-sys CLI) for Calculator, Task Manager & Device Manager
├── scripts/              # Rootless package fetcher, module/desktop stagers, EFI & Debian Trixie helpers
├── system/               # Xorg/JWM session scripts, packages lists, and desktop entries
├── tests/                # Offscreen unit/GUI tests, guard tests, QMP VM automation, and frame markers
├── build-eran.sh         # Rootless compact hybrid ISO builder
├── build.sh              # Full Debian 13 live-build ISO builder
├── Makefile              # Top-level build, test, and QEMU runner targets
└── test.py               # Offscreen EDE desktop shell test suite
```

---

## Documentation

- [BUILD.md](BUILD.md) — Detailed build instructions for compact and Debian 13 editions
- [INSTALL.md](INSTALL.md) — Live boot and GPT dual-firmware disk installation guide
- [ARCHITECTURE.md](ARCHITECTURE.md) — System layers and component breakdown
- [DECISIONS.md](DECISIONS.md) — Architecture and engineering decisions
- [PROGRESS.md](PROGRESS.md) — Evidence-based component status tracker
- [TEST_RESULTS.md](TEST_RESULTS.md) — Latest offscreen and QEMU test logs
- [HARDWARE.md](HARDWARE.md) — Virtual machine and hardware driver support matrix
- [ROADMAP.md](ROADMAP.md) — Phase-by-phase development roadmap
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md) — Current limitations and environment constraints
- [CHANGELOG.md](CHANGELOG.md) — Project changelog
- [CONTRIBUTING.md](CONTRIBUTING.md) & [SECURITY.md](SECURITY.md) — Contribution guidelines and security notes
