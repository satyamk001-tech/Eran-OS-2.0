# ERAN OS 2.0 · Afterglow

> **ERAN OS** — **Execution and Resource Administration Nucleus (Operating System)**  
> **Version:** `2.0` · **Codename:** `Afterglow` · **Architecture:** `x86_64` (`amd64`) · **Desktop:** `EDE` (**Eran Desktop Environment**)

**ERAN OS 2.0 ("Afterglow")** is a pure **C11** (`-std=c11 -Wall -Wextra -Werror -O2`) `x86_64` Linux operating system distribution and custom desktop environment (**EDE — Eran Desktop Environment**). Built directly over **X11**, **Cairo**, **PangoCairo**, **`librsvg`**, **`libpng16`**, and **`libjpeg`**—alongside C11 build/fetch utilities, POSIX `sh` initramfs wrappers, a compact hybrid BIOS + UEFI bootable live ISO, a dual-firmware GPT disk installer, Debian 13 (`trixie`) live/installer image pipelines, and pure-C QMP QEMU verification harnesses—ERAN OS runs natively with zero Python or Qt runtime dependencies.

> [!WARNING]
> **Development Image Notice:** Run and install these development images only inside a disposable virtual machine with a dedicated empty virtual disk. The compact disk installer overwrites the selected target disk, and the compact RAM edition uses automatic login without a production package repository or password lock screen. See [INSTALL.md](INSTALL.md) and [SECURITY.md](SECURITY.md).

---

## Table of Contents

- [Full Form & Identity](#full-form--identity)
- [Screenshots & Visual Evidence](#screenshots--visual-evidence)
- [System Architecture](#system-architecture)
- [Pure C11 Stack Overview](#pure-c11-stack-overview)
- [Built-in C11 Applications](#built-in-c11-applications)
- [Desktop Customization & Keyboard Shortcuts](#desktop-customization--keyboard-shortcuts)
- [Build Editions & ISO Profiles](#build-editions--iso-profiles)
- [Downloading & Installing the ISO](#downloading--installing-the-iso)
- [Quick Start (Compact Build)](#quick-start-compact-build)
- [Complete Makefile Reference](#complete-makefile-reference)
- [Automated Verification & CI](#automated-verification--ci)
- [Hardware & Kernel Driver Support](#hardware--kernel-driver-support)
- [Security & Privilege Separation](#security--privilege-separation)
- [Repository Structure](#repository-structure)
- [Documentation Index](#documentation-index)

---

## Full Form & Identity

| Term | Meaning | Scope |
|---|---|---|
| **ERAN OS** | **Execution and Resource Administration Nucleus (Operating System)** | Core OS distribution, init/boot pipeline, native system engine, and utilities |
| **EDE** | **Eran Desktop Environment** | Custom C11 X11/Cairo/Pango desktop shell (`eran-desktop`), dock, panel, palette, and settings |
| **Afterglow** | Release codename for **ERAN OS 2.0** | Dark navy/slate visual identity paired with the Street Pop SVG icon theme |

---

## Screenshots & Visual Evidence

### Compact Desktop & Street Pop Theme

| Desktop & App Launcher | Settings & Customization | Street Pop Icon Pack |
|---|---|---|
| ![ERAN OS Desktop](Eran-Desktop.png) | ![ERAN OS Settings](Eran-Settings.png) | ![Street Pop Icons](Eran-StreetPop.png) |

### Debian 13.8 Live & Combined Installer Previews

| Debian Live Desktop (UEFI) | Graphical Debian Installer | Compact Task Manager (UEFI Installed) |
|---|---|---|
| ![Debian Live UEFI Desktop](documentation/debian-live/uefi-desktop.png) | ![Debian Installer Modules](documentation/installer/modules.png) | ![Installed Task Manager](documentation/installer/compact-task-manager.png) |

---

## System Architecture

```mermaid
flowchart TB
    FW["Firmware: Legacy BIOS (SeaBIOS / i386-pc) & UEFI (OVMF / BOOTX64.EFI)"] --> GRUB["GRUB2: boot/grub.cfg (Live), scripts/bios-disk.cfg (Installed GPT), boot/trixie*.cfg"]
    GRUB --> KERNEL["Linux Kernel: 7.0.0-56-generic (Compact) / 6.12.117+deb13-amd64 (Debian 13.8)"]
    KERNEL --> INITLIVE["initramfs/init (Live RAM + depmod/modprobe + udhcpc)"]
    KERNEL --> INITDISK["initramfs/init-disk -> ext4 LABEL=ERAN_ROOT -> initramfs/init-installed"]
    KERNEL --> DEBLIVE["Debian Live Root (SquashFS + live-boot + LightDM)"]
    INITLIVE --> XORG["Display Stack: Xorg (fbdev / evdev) + JWM (system/jwm.xml)"]
    INITDISK --> XORG
    DEBLIVE --> XORG
    XORG --> EDE["EDE Shell: native/desktop/eran_desktop.c (/usr/bin/eran-desktop)"]
    EDE --> UI["Street Pop C11 UI Toolkit: native/ui/eran_ui.c + eran_cfg.c"]
    UI --> APPS["8 C11 GUI Apps: native/apps/*.c (/usr/bin/eran-*)"]
    APPS --> ENG["C11 System Engine: native/eran_*.c + liberan_native.so + eran-sys"]
    ENG --> LINUX["Linux Interfaces: /proc, /sys, statvfs, xrandr, lspci, ip, blkid, dpkg/apt"]
```

ERAN OS 2.0 is organized into six tightly scoped layers (see [ARCHITECTURE.md](ARCHITECTURE.md) and [DECISIONS.md](DECISIONS.md)):

1. **Boot & Firmware ([`boot/grub.cfg`](boot/grub.cfg), [`boot/trixie.cfg`](boot/trixie.cfg), [`boot/trixie-install.cfg`](boot/trixie-install.cfg), [`scripts/efi`](scripts/efi), [`scripts/bios-disk.cfg`](scripts/bios-disk.cfg))**
   - Hybrid ISO bootable under both **Legacy BIOS** (`grub-mkrescue` + `i386-pc`) and **UEFI** (standalone `BOOTX64.EFI`).
   - Compact GRUB menu provides `"Try Eran OS 2.0  /  Afterglow"`, `"Eran Recovery  /  text console"`, `"Hardware diagnostics  /  serial console"`, `"Restart"`, and `"Shut down"`.
   - Combined Debian installer ISO defaults to live boot and exposes `"Install Eran OS 2.0  /  Debian graphical installer"` via hotkey **I**.
   - Installed compact GPT disks boot via a **1 MiB** BIOS Boot partition, a **64 MiB** FAT32 EFI System Partition (`/EFI/BOOT/BOOTX64.EFI`), and an `ext4` root volume (`LABEL=ERAN_ROOT`).
2. **Kernel & Initramfs ([`kernel/`](kernel), [`initramfs/`](initramfs), [`scripts/desktop`](scripts/desktop))**
   - Compact ISO bundles Linux `7.0.0-56-generic` (`x86_64`) alongside essential storage, HID, NLS, filesystem, and network modules indexed via `depmod`.
   - [`initramfs/init`](initramfs/init) mounts pseudo-filesystems, loads drivers, configures loopback and DHCP (`udhcpc`), and starts EDE as `eran` (UID `1000`).
   - [`initramfs/init-disk`](initramfs/init-disk) locates `LABEL=ERAN_ROOT` via `blkid`, mounts `ext4`, and transfers execution via `switch_root` to `/sbin/init` ([`initramfs/init-installed`](initramfs/init-installed)) with ephemeral `tmpfs` `/tmp` and `/run`.
3. **Display & Window Session ([`system/start-ede`](system/start-ede), [`system/jwm.xml`](system/jwm.xml), [`system/eran-session`](system/eran-session))**
   - Starts Xorg (`fbdev` over `simpledrm`), `evdev` input drivers, JWM, and `eran-desktop --eran-session`.
   - Supports bilingual **English + Hindi (InScript)** XKB keyboard layout switching (`setxkbmap` / **Alt+Shift**) with Noto Devanagari font fallback.
4. **C11 Street Pop Toolkit & Config ([`native/ui/eran_ui.c`](native/ui/eran_ui.c), [`native/ui/eran_cfg.c`](native/ui/eran_cfg.c))**
   - Native X11 window management (`XCreateWindow`, XIM/XIC UTF-8 key events, `_NET_WM_*` hints, `override_redirect` popups, multi-window event loop) paired with double-buffered Cairo rendering, PangoCairo font layout (`"Inter, DejaVu Sans, Noto Sans Devanagari"`), and `librsvg` / `libpng16` / `libjpeg` decoding.
   - Supports both interactive X11 execution and headless offscreen PNG capture (`ERAN_WIN_OFFSCREEN`) for automated testing and previews.
   - Persists preferences (accents, dock position/size, clock mode, wallpaper, keyboard layouts, high-contrast text) in `$HOME/.config/Eran/Desktop.conf`.
5. **Eran Desktop Environment ([`native/desktop/eran_desktop.c`](native/desktop/eran_desktop.c), [`desktop/assets/`](desktop/assets))**
   - Owns the multi-mode wallpaper canvas, top panel, customizable dock (**Left / Bottom / Right**, **36 / 48 / 56 px**), `.desktop` launcher cache, active window switcher (`wmctrl`), global Command Palette (`SIGUSR1` / `Super+Space`), App Launcher (`SIGUSR2` / `Super+A`), Focus Timer, Quick Notes, Calendar, Quick Settings, and Control Center (`Settings`).
6. **C11 System Engine & Applications ([`native/eran_native.h`](native/eran_native.h), [`native/apps/`](native/apps))**
   - All applications read live Linux `/proc`, `/sys`, `statvfs`, `xrandr`, `lspci`, `ip`, `wmctrl`, `blkid`, `dpkg`, and `apt` interfaces directly with zero fabricated metrics.

---

## Pure C11 Stack Overview

| Component | Source Files | Compiled Output | Responsibility |
|---|---|---|---|
| **Core Engine** | `native/eran_util.c`, `eran_calc.c`, `eran_sysmon.c`, `eran_devmgr.c`, `eran_cli.c` | `native/liberan_native.so`, `native/eran-sys` | Recursive-descent math evaluator (`eran_calc_eval`), `/proc` delta CPU/memory/uptime/network/process scanners (`eran_scan_procs`, `eran_read_meminfo`), `/sys` hardware inventory |
| **UI Toolkit & Config** | `native/ui/eran_ui.c`, `eran_ui.h`, `eran_cfg.c`, `eran_cfg.h` | Linked into desktop & apps | X11/Cairo/Pango/`librsvg` widgets, tables, text views, offscreen PNG mode, INI config |
| **Desktop Shell** | `native/desktop/eran_desktop.c` | `build/bin/eran-desktop` | Wallpaper engine, top panel, dock, Command Palette (`SIGUSR1`), App Launcher (`SIGUSR2`), Settings, Notes, Focus Timer, XKB switcher, high-contrast toggle |
| **Build, Fetch & Repo Tools** | `native/tools/eran_fetch.c`, `eran_manifest.c`, `eran_pack_theme.c`, `eran_trixie_fetch.c`, `eran_apt_refresh.c`, `eran_monitor.c`, `eran_gallery.c`, `eran_sha256.c` | `build/bin/eran-*` | Threaded `apt-cache` + `curl` `.deb` fetcher with FIPS 180-4 SHA-256 verification, Debian archive verifier, scoped APT refresh helper, shared-library manifest collector, SVG theme packer, QMP/UNIX socket monitor, asset sheet renderer |
| **Test Harnesses** | `native/tests/test_c_apps.c`, `eran_vm.c`, `verify_vm_c.c`, `ui_vm_c.c`, `trixie_vm.c`, `installer_vm.c` | `build/bin/test_c_apps`, `verify_vm`, `ui_vm`, `trixie_vm`, `installer_vm` | Offscreen UI/unit test suite (9 suites) + QMP QEMU automation with synchronous key events, OVMF UEFI support & RGB pixel verification |

---

## Built-in C11 Applications

| Application | Source | Flags / Modes | Capabilities | Status |
|---|---|---|---|---|
| **Eran Files & Text Editor** | [`native/apps/files.c`](native/apps/files.c) | default, `--this-pc`, `--trash`, `--editor` | Directory browser, hidden-file toggle, **This PC** mounts/capacity, **Eran Trash** freedesktop `.trashinfo` move/restore/purge/empty, and UTF-8 editor (`Ctrl+S` save, `Ctrl+Z` undo) | **VM Tested** |
| **Eran Task Manager** | [`native/apps/taskmgr.c`](native/apps/taskmgr.c) | — | Live `/proc` delta CPU, RAM/swap, net I/O, uptime cards; filterable/sortable process table; `SIGTERM`/`SIGKILL` with `PID <= 1` guard; Resources & Storage tab | **VM Tested** |
| **Eran Device Manager** | [`native/apps/devmgr.c`](native/apps/devmgr.c) | — | 7 hardware views (`System/CPU`, `PCI`, `USB`, `Storage`, `Network`, `Display/Input`, `Modules`) reading `/sys`, `/proc`, `lspci`, `ip`, `xrandr` + text report export | **VM Tested** |
| **Eran Calculator** | [`native/apps/calc.c`](native/apps/calc.c) | — | Standard & scientific calculator (`+`, `-`, `*`, `/`, `%`, `^`, `sqrt`, `sin`/`cos`/`tan` [deg], `log`, `ln`, `abs`, `pi`, `e`) powered by `eran_calc_eval` | **VM Tested** |
| **Eran Photos** | [`native/apps/photos.c`](native/apps/photos.c) | `[image path]` | PNG, JPEG, and SVG viewer with zoom controls, 90° rotation, directory next/previous cycling, and **Set Wallpaper** integration | **VM Tested** |
| **Eran Assistant** | [`native/apps/assistant.c`](native/apps/assistant.c) | — | Offline system-aware assistant querying live `/proc`, `/sys`, storage, network state, and launching Eran apps | **VM Tested** |
| **Eran Updater & Recovery** | [`native/apps/updater.c`](native/apps/updater.c) | — | **Packages** (`/etc/eran-packages.txt`, `dpkg` queries, APT upgrade previews, `pkexec` + `eran_apt_refresh` on installed Debian, threaded HTTPS `curl` check) and **Recovery** tabs (user folder repair, config reset backup, support bundle export) | **VM Tested** |
| **Eran OS Installer** | [`native/apps/installer.c`](native/apps/installer.c), [`eran-install-run.c`](applications/eran-installer/eran-install-run.c) | GUI, `--auto` | Target eligibility guards (`eran_validate_target` checks whole-disk/mount/swap/holder/ro/size), GPT `sfdisk`, 64 MiB FAT32 ESP (`BOOTX64.EFI`), `ext4` root, and `grub-bios-setup` | **VM Tested** |
| **Eran Terminal** | [`system/packages`](system/packages), [`scripts/desktop`](scripts/desktop) | `Ctrl+Alt+T` | Configured `xterm` wrapper (compact) / `xfce4-terminal` link (Debian profile) | **VM Tested** |

---

## Desktop Customization & Keyboard Shortcuts

- **Command Palette (`SIGUSR1` / `Super+Space` / `Ctrl+K`)** launches `.desktop` applications and built-in shell commands (`@keyboard`, `@appearance`, `@dock`, `@focus`, `@notes`, `@cycle`, plus high-contrast text search and `i3lock` Lock Screen on installed Debian sessions).
- **Street Pop Theme ([`desktop/assets/`](desktop/assets))**: 8 color accents, **3 clock display modes**, **3 dock positions** (`Left`, `Bottom`, `Right`), **3 dock icon sizes** (`36`, `48`, `56 px`), high-contrast text mode, and bundled wallpapers (`afterglow.png`, `alpine.png`, `horizon.png`).

| Shortcut | Action |
|---|---|
| `Super+Space` / `Ctrl+K` | Open global **Command Palette** (`SIGUSR1`) |
| `Super+A` | Open **Applications Launcher** (`SIGUSR2`) |
| `Super+E` | Launch **Eran Files** |
| `Super+D` | Toggle **Show Desktop** |
| `Ctrl+Alt+T` | Launch **Eran Terminal** |
| `Ctrl+Shift+F` | Toggle **Focus Timer** |
| `Ctrl+Shift+N` | Toggle **Quick Notes** |
| `Alt+Shift` | Toggle active XKB keyboard layout (**English** ↔ **Hindi InScript**) |
| `Alt+Tab` | Cycle open windows |

---

## Build Editions & ISO Profiles

| Edition / Profile | Entrypoint | Privileges | Firmware & Kernel | Notes & Status |
|---|---|---|---|---|
| **Compact RAM + Installer ISO** | `build-eran.sh` / `make iso` | Rootless | BIOS + UEFI (`7.0.0-56-generic`) | **Build Verified & VM Tested** (`~102 MiB` ISO; EDE + 8 C apps + GPT/UEFI/BIOS disk installer; zero Python runtime) |
| **Debian 13.8 Live-Only Preview** | `make debian-live` (`scripts/trixie-live`) | Rootless (user/mount ns + `fakeroot`) | BIOS + UEFI (`6.12.117+deb13-amd64`) | **Build Verified & VM Tested** (`~913 MiB` live ISO; verified 841 signed Debian packages, GStreamer PTP capabilities, BIOS + UEFI QEMU desktop & Calculator) |
| **Combined Debian 13.8 Live + Installer** | `make debian-installer` (`scripts/trixie-di`) | Rootless (user/mount ns + `fakeroot`) | BIOS + UEFI (`6.12.117+deb13-amd64`) | **Build Verified & VM Tested** (live desktop BIOS + UEFI; pressing **I** in GRUB launches graphical Debian Installer with 380 local d-i udebs; automated UEFI install onto 10 GiB in-memory `zstd` `nbdkit` disk + disk-only reboot verified via `make test-debian-install` / `debian_disk_vm`) |
| **Full Privileged Debian 13 `live-build`** | `sudo bash build.sh` / `.github/workflows/eran-2.yml` | Root (`sudo` / container) | BIOS + UEFI | **Staged & Validated** (`bash tests/full-stage` passes; `system/packages` adds Firefox ESR, VLC, PipeWire, NetworkManager, Bluetooth, `i3lock`, Synaptic; `system/developer.packages` adds C/C++ headers) |

---

## Downloading & Installing the ISO

Prebuilt development ISOs are published on the [GitHub Releases (`v2.0.0-afterglow`)](https://github.com/satyamk001-tech/Eran-OS-2.0/releases/tag/v2.0.0-afterglow) page.

> [!CAUTION]
> **Disposable VM Only:** Never attach a physical hard drive or install onto a host OS disk. The installer overwrites the selected target disk, and physical hardware has not been tested. See [INSTALL.md](INSTALL.md) and [SECURITY.md](SECURITY.md).

### 1. Choose & Verify an ISO

| ISO File | Size | What It Does |
|---|---|---|
| `Eran-OS-2.0-Afterglow-amd64.iso` | `~102 MiB` | Compact C11 RAM live desktop + fast dual-firmware GPT installer (`eran-installer`) |
| `Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso` | `~1.1 GiB` | Combined Debian 13.8 live desktop + graphical Debian Installer (`Install Eran OS 2.0`) |
| `Eran-OS-2.0-Afterglow-trixie-live-amd64.iso` | `~913 MiB` | Debian 13.8 live-only session (no disk installer included) |

Download the `.iso` and its matching `.sha256` file from [Releases](https://github.com/satyamk001-tech/Eran-OS-2.0/releases/tag/v2.0.0-afterglow) and verify integrity before booting:

```bash
sha256sum -c Eran-OS-2.0-Afterglow-amd64.iso.sha256
# or for the Debian combined installer ISO:
sha256sum -c Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso.sha256
```

### 2. Create a Disposable Virtual Machine (VirtualBox or QEMU)

- **VirtualBox**:
  1. Create a new VM (`Type: Linux`, `Version: Debian (64-bit)` or `Other Linux (64-bit)`).
  2. Allocate **2048 MB+ RAM** and **2 vCPUs**.
  3. Create a **new blank virtual disk** (`.vdi` — at least **2 GiB** for the compact ISO, or **10+ GiB** for the Debian combined installer ISO).
  4. Under **Settings → System**, either enable **Enable EFI (special OSes only)** for UEFI or leave it unchecked for Legacy BIOS.
  5. Under **Settings → Storage**, attach your downloaded `.iso` to the Optical Drive, then start the VM.
- **QEMU** (if built locally in `dist/`):
  - `make run` (Legacy BIOS) or `make run-uefi` (OVMF UEFI).

### 3. Installing the Compact ISO (`Eran-OS-2.0-Afterglow-amd64.iso`)

1. At the GRUB menu, select **Try Eran OS 2.0 / Afterglow** to boot into the live EDE desktop.
2. Open **Applications** (or press `Super+Space` / `Ctrl+K`) and launch **Install Eran OS**.
3. Select the blank target virtual disk (e.g., `/dev/vda` or `/dev/sda`), set a username and hostname, and click **Install Eran OS 2.0**.
4. The installer creates a dual-firmware GPT layout:
   - Partition 1: `1 MiB` BIOS Boot partition (`grub-bios-setup` `core.img`)
   - Partition 2: `64 MiB` FAT32 EFI System Partition (`ERAN_EFI` with `/EFI/BOOT/BOOTX64.EFI`, kernel, stage-1 initrd, `/boot/eran-disk.cfg`)
   - Partition 3: `ext4` root filesystem (`ERAN_ROOT`)
5. Power off the VM, detach the `.iso` from the optical drive, and boot from the virtual disk in either **UEFI** or **Legacy BIOS** mode.

*(For automated headless disposable-VM testing with an unpartitioned `/dev/vda` virtio disk, the CLI supports `eran-installer --auto --disk /dev/vda --user eran --hostname eran`, or run `make test-vm-offline`.)*

### 4. Installing the Combined Debian 13.8 ISO (`Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso`)

1. Boot the ISO in **UEFI** or **Legacy BIOS** mode.
2. The GRUB menu defaults to the live desktop; press **`I`** at the GRUB menu to select **Install Eran OS 2.0 / Debian graphical installer**.
3. Follow the Debian Installer prompts to partition the blank virtual disk, create your user account, install GRUB, and power off.
4. Detach the `.iso` and boot from the installed virtual disk. *(Live-only `Eran-OS-2.0-Afterglow-trixie-live-amd64.iso` boots straight into the live desktop and does not contain an installer.)*

---

## Quick Start (Compact Build)

### Prerequisites (Ubuntu 26.04 `x86_64` Compact Build)

Rootless builds (`build-eran.sh`) require no `sudo` or KVM and use staged libraries/headers from `apt-get` downloads:

- **Host Tools**: `gcc` (C11, tested on `15.2.0`), `make`, `bash`, `curl`, `dpkg-deb`, `cpio`, `zstd`, `grub-mkrescue`, `xorriso`, `busybox-static`, `depmod`, `desktop-file-utils`
- **Kernel Modules**: `/lib/modules/7.0.0-56-generic` (matching `kernel/config`)
- **C Development Headers**: Staged into `build/dev/` from [`system/dev.packages`](system/dev.packages) via `make dev-deps` (X11, XCB, Cairo, Pixman, Pango, GLib, HarfBuzz, FriBidi, `librsvg2`, `gdk-pixbuf`, `libpng`, `libjpeg`, `freetype2`, `fontconfig`)
- **QEMU Verification**: `qemu-system-x86_64`, `qemu-img`, and `OVMF` UEFI firmware (`ovmf`)

### Build, Test & Boot Workflow

```bash
# 1. Stage runtime userspace libraries (build/tools) and C -dev headers (build/dev)
make dependencies dev-deps

# 2. Validate shell scripts, GRUB configs, and strict C11 compilation (-Wall -Wextra -Werror)
make check-source

# 3. Compile C tools, native engine, desktop shell, 8 apps, and run all 9 offscreen C tests
make tools test

# 4. Build the compact hybrid BIOS + UEFI ISO and verify its SHA-256 checksum
make iso       # or `make release` to run `test`, build ISO, and verify SHA-256

# 5. Boot interactively in QEMU
make run       # Legacy BIOS (SeaBIOS)
make run-uefi  # UEFI (OVMF)
```

Build outputs are written to `dist/`:
- `dist/Eran-OS-2.0-Afterglow-amd64.iso` (+ `.sha256`, `-packages.txt`, `-build.log`)

---

## Complete Makefile Reference

| Target | Purpose |
|---|---|
| `make dependencies` / `make dev-deps` | Fetch staged runtime `.deb` packages (`build/tools`) and C `-dev` headers (`build/dev`) via `eran-fetch` |
| `make configure` / `make kernel` / `make bootloader` | Verify host tools, extract & SHA-256 check Linux kernel package, check GRUB scripts |
| `make native` / `make tools` / `make desktop` / `make applications` | Compile `liberan_native.so` + `eran-sys`, build utilities (`build/bin/eran-*`), `eran-desktop`, and all 8 C11 GUI apps |
| `make check-source` | Run `bash -n`, `sh -n`, `grub-script-check`, and `gcc -std=c11 -Wall -Wextra -Werror -fsyntax-only` across every source file |
| `make test` | Build and run `./build/bin/test_c_apps` (9 offscreen C unit/GUI suites + `eran-sys` CLI checks) |
| `make iso` / `make release` | Build compact hybrid BIOS + UEFI ISO (`build-eran.sh`) and verify SHA-256 checksum |
| `make run` / `make run-uefi` | Boot the compact ISO interactively in QEMU SeaBIOS or OVMF UEFI (`tests/vm`) |
| `make test-ui` / `make test-keyboard` | Run pure-C QMP UI & bilingual English/Hindi XKB verification (`build/bin/ui_vm`) |
| `make test-vm-offline` / `make test-vm` | Run automated virtual disk install, Task Manager, UEFI/BIOS boot & `ext4` persistence checks (`build/bin/verify_vm`) |
| `make debian-plan` / `make debian-live` | Resolve & fetch signed Debian 13.8 package plan and build live-only Debian ISO (`scripts/trixie-live`) |
| `make debian-installer` / `make probe-installer` | Fetch local Debian Installer udebs (`scripts/trixie-di-fetch`), build combined ISO (`scripts/trixie-di`), and probe graphical installer |
| `make test-trixie` / `make test-trixie-uefi` | Boot Debian 13.8 live-only ISO in diskless QEMU (BIOS / UEFI) and verify desktop + Calculator |
| `make test-installer-live` / `make test-installer-live-uefi` | Boot combined Debian ISO live entry in QEMU (BIOS / UEFI) and verify desktop + Calculator |
| `make test-debian-install` | Run automated UEFI Debian installation onto a 10 GiB in-memory `zstd` `nbdkit` disk + disk-only reboot check (`debian_disk_vm`) |
| `make test-capabilities` | Verify exact GStreamer PTP helper capabilities, owner, and mode inside both Debian ISOs |
| `make clean` | Remove transient `build/` and `out/` artifacts while preserving `build/debs` and `build/tools` caches |

---

## Automated Verification & CI

### GitHub Actions Workflows

- [`.github/workflows/eran-checks.yml`](.github/workflows/eran-checks.yml) — Runs on pushes and pull requests: installs C toolchain + X11/Cairo/Pango/`librsvg` dev packages, runs `make check-source desktop applications`, `make test`, and `bash tests/full-stage`.
- [`.github/workflows/eran-2.yml`](.github/workflows/eran-2.yml) — Manual (`workflow_dispatch`) Debian 13 (`trixie`) container `live-build` (`build.sh`) + `vm-check.sh` boot screenshot artifact capture.

### Verification Scope

- **Compact ISO**: `make check-source`, `make tools test` (9 offscreen C suites), `bash tests/full-stage`, `make test-vm-offline` (virtual disk install, UEFI & BIOS boot, Task Manager process grid, `persist.txt` persistence), and `make test-ui` (QMP mouse/keyboard + bilingual XKB switching) have all passed on verified builds.
- **Debian 13.8 Previews**: `make test-capabilities`, `make test-trixie`, `make test-trixie-uefi`, `make test-installer-live`, `make test-installer-live-uefi`, `make probe-installer`, and `make test-debian-install` (`debian_disk_vm`) verified live desktop, Calculator, installer component loading, and full automated UEFI installation + disk-only reboot in QEMU.
- **Not Yet Verified**: Physical bare-metal PCs, USB stick flashing, hardware GPU/audio/Wi-Fi/Bluetooth, BIOS-mode Debian disk install, and interactive graphical login on installed Debian (see [TEST_RESULTS.md](TEST_RESULTS.md) and [KNOWN_ISSUES.md](KNOWN_ISSUES.md)).

---

## Hardware & Kernel Driver Support

- **Compact Kernel**: Linux `7.0.0-56-generic` (`x86_64`)
- **Debian 13.8 Kernel**: Linux `6.12.117+deb13-amd64` (`x86_64`)
- **Bundled Compact Drivers (`scripts/desktop` / `build-eran.sh`)**:
  - **Input**: `psmouse`, `hid`, `hid-generic`, `usbhid`
  - **Storage**: `ahci`, `libahci`, `nvme`, `nvme-core`, `nvme-auth`, `nvme-keyring`, `hkdf`, `usb-storage`, `uas` (plus `virtio_blk` built in)
  - **Filesystems**: `isofs`, `overlay`, `nls_iso8859-1`, `nls_utf8` (with `ext4`, `vfat`, `squashfs`, `nls_cp437` built in)
  - **Networking**: `e1000`, `e1000e` (with `virtio_net` built in)
- **Full Debian Profile (`system/packages`)**: Targets PipeWire audio, NetworkManager/Wi-Fi, Bluetooth, and desktop GPU DRM drivers (`amdgpu`/`i915`/`nouveau`). See [HARDWARE.md](HARDWARE.md).

---

## Security & Privilege Separation

- **Unprivileged Graphical Session**: Early boot runs as `root` in initramfs, then switches to UID `1000` (`eran` or installed username) for JWM and `eran-desktop`.
- **Isolated Xorg**: [`system/start-ede`](system/start-ede) generates a per-session random `MIT-MAGIC-COOKIE-1` in `$XDG_RUNTIME_DIR/auth` (`0600`) and launches Xorg with `-nolisten tcp`.
- **Compact Installer Guard (`eran-install-run.c` + `eran_validate_target`)**: Live-only setuid wrapper accepts UID `0` or `1000`, resets environment variables, and is automatically removed from installed disks; `eran_validate_target` rejects active mounts, swap partitions, block holders, read-only devices, and undersized/non-whole disks.
- **Debian Privilege Boundary (`eran_apt_refresh.c`)**: Non-setuid helper invoked via `pkexec`; rejects live media, verifies root credentials, clears environment/cwd, rejects extra arguments, and executes only the absolute APT index refresh.
- **TLS / HTTPS**: Bundles `/etc/ssl/certs/ca-certificates.crt` (`SSL_CERT_FILE`) for verified HTTPS package/mirror checks.

---

## Repository Structure

```text
.
├── .github/workflows/    # GitHub Actions CI (C checks/tests & Debian 13 live-build)
├── applications/         # .desktop launcher metadata & live setuid wrapper (eran-install-run.c)
├── boot/                 # GRUB2 configs for compact ISO and Debian Trixie BIOS/EFI/Installer
├── demo/                 # Asset preview templates & HTML gallery
├── desktop/              # Street Pop SVG icon library, wallpapers, and theme assets (desktop/assets/)
├── documentation/        # Architecture specs, CI notes, Debian/installer screenshots & Milestone 7 logs
├── initramfs/            # Early-boot live init (init), disk root finder (init-disk), switch_root init
├── kernel/               # Kernel version, .deb filename, and SHA-256 verification config
├── native/               # Pure C11 codebase (-std=c11 -Wall -Wextra -Werror -O2)
│   ├── eran_*.c/.h       # Core engine (liberan_native.so, eran-sys CLI: calc, mem, ps, devices)
│   ├── ui/               # Street Pop X11/Cairo/Pango/librsvg toolkit & INI config (eran_ui.c, eran_cfg.c)
│   ├── desktop/          # EDE desktop shell (eran_desktop.c)
│   ├── apps/             # All 8 C11 GUI apps (files, calc, taskmgr, devmgr, photos, updater, assistant, installer)
│   ├── tools/            # C11 utilities (eran_fetch, eran_manifest, eran_pack_theme, eran_trixie_fetch, eran_apt_refresh, eran_monitor, eran_gallery)
│   └── tests/            # Pure-C test harnesses (test_c_apps, eran_vm, verify_vm_c, ui_vm_c, trixie_vm, installer_vm)
├── scripts/              # POSIX sh wrappers & stagers (fetch, manifest, trixie-*, desktop, efi, stage-full-apps)
├── system/               # Xorg/JWM configs, X11 session launch scripts, compact/dev/full/developer package lists
├── tests/                # Standalone QEMU launcher (tests/vm), monitor wrapper, and Debian staging test (tests/full-stage)
├── build-eran.sh         # Rootless compact hybrid BIOS+UEFI ISO builder
├── build.sh              # Privileged Debian 13 live-build orchestrator
└── Makefile              # Unified build, staging, C test, Debian preview, ISO, and QEMU targets
```

---

## Documentation Index

- [AGENTS.md](AGENTS.md) — C11 engineering rules, host constraints, and standard workflow
- [ARCHITECTURE.md](ARCHITECTURE.md) — System layers and component breakdown
- [BUILD.md](BUILD.md) — Detailed build instructions for compact, Debian live, and combined installer editions
- [INSTALL.md](INSTALL.md) — Live boot and dual-firmware GPT installation guide
- [DECISIONS.md](DECISIONS.md) — Technical trade-offs and engineering decision log
- [PROGRESS.md](PROGRESS.md) — Component-by-component evidence-based status tracker
- [TEST_RESULTS.md](TEST_RESULTS.md) — Offscreen C11, staging, Debian preview, and QEMU BIOS/UEFI test logs
- [HARDWARE.md](HARDWARE.md) — Bundled kernel modules and VM/hardware compatibility matrix
- [ROADMAP.md](ROADMAP.md) — Phased development roadmap
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md) — Current limitations and workspace storage constraints
- [CURRENT_TASK.md](CURRENT_TASK.md) & [NEXT_STEPS.md](NEXT_STEPS.md) — Active checkpoint summary and upcoming tasks
- [CHANGELOG.md](CHANGELOG.md), [CONTRIBUTING.md](CONTRIBUTING.md), & [SECURITY.md](SECURITY.md) — Release history, contribution rules, and security model
- [documentation/UPSTREAM.md](documentation/UPSTREAM.md) & [documentation/installer/README.md](documentation/installer/README.md) — Upstream CI instructions and installer evidence index
