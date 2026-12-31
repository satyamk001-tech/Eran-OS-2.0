# Eran OS 2.0 · Afterglow

**Eran OS 2.0 ("Afterglow")** is a pure **C11** (`-std=c11 -Wall -Wextra -Werror -O2`) `x86_64` Linux distribution and custom desktop environment (**EDE — Eran Desktop Environment**). Built directly over X11, Cairo, PangoCairo, `librsvg`, `libpng16`, and `libjpeg`—with C11 build/fetch utilities, POSIX `sh` initramfs wrappers, a compact **102 MiB** (`238,458` initrd cpio blocks) hybrid BIOS + UEFI bootable live ISO, a dual-firmware GPT disk installer, and pure-C QMP QEMU verification harnesses—Eran OS runs natively without Python or Qt runtimes.

> [!WARNING]
> **Development Image Notice:** Run and install this image only inside a disposable virtual machine with a dedicated empty virtual disk. The installer overwrites the selected target disk, and the compact RAM edition has no authenticated desktop login or production package repository service. See [INSTALL.md](INSTALL.md) and [SECURITY.md](SECURITY.md).

---

## Screenshots

| Desktop & App Launcher | Settings & Customization | Street Pop Icon Pack |
|---|---|---|
| ![Eran OS Desktop](Eran-Desktop.png) | ![Eran OS Settings](Eran-Settings.png) | ![Street Pop Icons](Eran-StreetPop.png) |

---

## System Architecture

```mermaid
flowchart TB
    FW["Firmware: Legacy BIOS (SeaBIOS / i386-pc) & UEFI (OVMF / BOOTX64.EFI)"] --> GRUB["GRUB2: boot/grub.cfg (Live) & scripts/bios-disk.cfg (Installed GPT)"]
    GRUB --> KERNEL["Linux Kernel 7.0.0-56-generic (x86_64) + zstd Initramfs"]
    KERNEL --> INITLIVE["initramfs/init (Live RAM + udhcpc + modprobe)"]
    KERNEL --> INITDISK["initramfs/init-disk -> ext4 LABEL=ERAN_ROOT -> initramfs/init-installed"]
    INITLIVE --> XORG["Display Stack: Xorg (fbdev / evdev) + JWM (system/jwm.xml)"]
    INITDISK --> XORG
    XORG --> EDE["EDE Shell: native/desktop/eran_desktop.c (/usr/bin/eran-desktop)"]
    EDE --> UI["Street Pop C11 UI Toolkit: native/ui/eran_ui.c + eran_cfg.c"]
    UI --> APPS["8 C11 GUI Apps: native/apps/*.c (/usr/bin/eran-*)"]
    APPS --> ENG["C11 System Engine: native/eran_*.c + liberan_native.so + eran-sys"]
    ENG --> LINUX["Linux Interfaces: /proc, /sys, statvfs, xrandr, wmctrl, ip, blkid"]
```

Eran OS 2.0 is organized into six tightly scoped layers (see [ARCHITECTURE.md](ARCHITECTURE.md) and [DECISIONS.md](DECISIONS.md)):

1. **Boot & Firmware ([`boot/grub.cfg`](boot/grub.cfg), [`scripts/efi`](scripts/efi), [`scripts/bios-disk.cfg`](scripts/bios-disk.cfg))**
   - Hybrid ISO bootable under both **Legacy BIOS** (`grub-mkrescue` + `i386-pc`) and **UEFI** (standalone `BOOTX64.EFI`).
   - GRUB menu provides `"Try Eran OS 2.0  /  Afterglow"`, `"Eran Recovery  /  text console"`, `"Hardware diagnostics  /  serial console"`, `"Restart"`, and `"Shut down"`.
   - Installed GPT disks boot via a **1 MiB** BIOS Boot partition, a **64 MiB** FAT32 EFI System Partition (`/EFI/BOOT/BOOTX64.EFI`), and an `ext4` root volume (`LABEL=ERAN_ROOT`).
2. **Kernel & Initramfs ([`kernel/`](kernel), [`initramfs/`](initramfs), [`scripts/desktop`](scripts/desktop))**
   - Compact ISO bundles Linux `7.0.0-56-generic` (`x86_64`) alongside essential storage, HID, NLS, filesystem, and network modules (`ahci`, `nvme*`, `usb-storage`, `virtio_blk`, `psmouse`, `hid*`, `usbhid`, `isofs`, `overlay`, `nls_*`, `e1000*`, `virtio_net`) indexed via `depmod`.
   - [`initramfs/init`](initramfs/init) mounts pseudo-filesystems, loads kernel drivers, configures loopback and DHCP (`udhcpc`), and launches EDE as `eran` (UID `1000`).
   - [`initramfs/init-disk`](initramfs/init-disk) locates `LABEL=ERAN_ROOT` via `blkid`, mounts `ext4`, and hand-offs via `switch_root` to `/sbin/init` ([`initramfs/init-installed`](initramfs/init-installed)) with `tmpfs` `/tmp` and `/run`.
3. **Display & Window Session ([`system/start-ede`](system/start-ede), [`system/jwm.xml`](system/jwm.xml), [`system/eran-session`](system/eran-session))**
   - Starts Xorg (`fbdev`), `evdev` input drivers, JWM, and `eran-desktop --eran-session`.
   - Supports bilingual **English + Hindi (InScript)** XKB keyboard layout switching (`setxkbmap` / **Alt+Shift**) with Noto Devanagari font fallback.
4. **C11 Street Pop Toolkit & Config ([`native/ui/eran_ui.c`](native/ui/eran_ui.c), [`native/ui/eran_cfg.c`](native/ui/eran_cfg.c))**
   - Native X11 window management (`XCreateWindow`, XIM/XIC UTF-8 key events, `_NET_WM_*` hints, `override_redirect` popups, multi-window event loop) paired with double-buffered Cairo rendering, PangoCairo font layout (`"Inter, DejaVu Sans, Noto Sans Devanagari"`), and `librsvg` / `libpng16` / `libjpeg` decoding.
   - Supports both interactive X11 execution and headless offscreen PNG capture (`ERAN_WIN_OFFSCREEN`) for automated testing and previews.
   - Persists preferences in `$HOME/.config/Eran/Desktop.conf` via `[General]` INI parsing.
5. **Eran Desktop Environment ([`native/desktop/eran_desktop.c`](native/desktop/eran_desktop.c), [`desktop/assets/`](desktop/assets))**
   - Owns the multi-mode wallpaper canvas, top bar, customizable dock (**Left / Bottom / Right**, **36 / 48 / 56 px**), `.desktop` launcher cache, active window switcher (`wmctrl`), global Command Palette (`SIGUSR1` / `Super+Space`), App Launcher (`SIGUSR2` / `Super+A`), Focus Timer, Quick Notes, Calendar, Quick Settings, and Control Center (`Settings`).
6. **C11 System Engine & Applications ([`native/eran_native.h`](native/eran_native.h), [`native/apps/`](native/apps))**
   - All utilities read live Linux `/proc`, `/sys`, `statvfs`, `xrandr`, `lspci`, `ip`, `wpctl`, `wmctrl`, and `blkid` interfaces with no fabricated metrics.

---

## Pure C11 Stack Overview

| Component | Source Files | Compiled Binary / Library | Responsibility |
|---|---|---|---|
| **Core Engine** | `native/eran_util.c`, `eran_calc.c`, `eran_sysmon.c`, `eran_devmgr.c`, `eran_cli.c` | `native/liberan_native.so`, `native/eran-sys` | Safe recursive-descent math parser (`eran_calc_eval`), `/proc` delta CPU/memory/uptime/network/process scanners (`eran_scan_procs`, `eran_read_meminfo`), `/sys` hardware inventory |
| **UI Toolkit & Config** | `native/ui/eran_ui.c`, `eran_ui.h`, `eran_cfg.c`, `eran_cfg.h` | Linked into desktop & apps | X11/Cairo/Pango/`librsvg` widgets, tables, text views, offscreen PNG mode, INI config |
| **Desktop Shell** | `native/desktop/eran_desktop.c` | `build/bin/eran-desktop` | Wallpaper engine, top panel, dock, Command Palette (`SIGUSR1`), App Launcher (`SIGUSR2`), Settings, Notes, Focus Timer, XKB switcher |
| **Build & Fetch Tools** | `native/tools/eran_fetch.c`, `eran_manifest.c`, `eran_pack_theme.c`, `eran_trixie_fetch.c`, `eran_gallery.c`, `eran_sha256.c` | `build/bin/eran-*` | Threaded `apt-cache` + `curl` `.deb` downloader with FIPS 180-4 SHA-256 verification, shared-library runtime manifest collector, SVG theme packer, asset gallery renderer |
| **Test Harnesses** | `native/tests/test_c_apps.c`, `eran_vm.c`, `verify_vm_c.c`, `ui_vm_c.c` | `build/bin/test_c_apps`, `verify_vm`, `ui_vm` | Offscreen UI/unit test suite (9 suites) + QMP QEMU automation with synchronous key events & RGB pixel checks |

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
| **Eran Updater & Recovery** | [`native/apps/updater.c`](native/apps/updater.c) | — | Unclipped **Packages** (`/etc/eran-packages.txt`, threaded HTTPS `curl` check) and **Recovery** tabs (user folder repair, config reset backup, support bundle export) | **VM Tested** |
| **Eran OS Installer** | [`native/apps/installer.c`](native/apps/installer.c), [`eran-install-run.c`](applications/eran-installer/eran-install-run.c) | GUI, `--auto` | Target eligibility guards (`eran_validate_target` checks whole-disk/mount/swap/holder/ro/size), GPT `sfdisk`, 64 MiB FAT32 ESP (`BOOTX64.EFI`), `ext4` root, and `grub-bios-setup` | **VM Tested** |
| **Eran Terminal** | [`system/packages`](system/packages) | `Ctrl+Alt+T` | Configured `xterm` wrapper | **VM Tested** |

---

## Desktop Customization & Keyboard Shortcuts

- **Command Palette (`SIGUSR1`)** supports launching `.desktop` applications plus built-in commands `@keyboard`, `@appearance`, `@dock`, `@focus`, `@notes`, and `@cycle`.
- **Street Pop Theme ([`desktop/assets/`](desktop/assets))**: 8 color accents, **3 clock display modes**, **3 dock positions** (`Left`, `Bottom`, `Right`), **3 dock icon sizes** (`36`, `48`, `56 px`), and bundled high-resolution wallpapers (`horizon.png`, `Afterglow`, etc.).

| Shortcut | Action |
|---|---|
| `Super+Space` / `Ctrl+K` | Open global **Command Palette** (`SIGUSR1`) |
| `Super+A` | Open **Applications Launcher** (`SIGUSR2`) |
| `Ctrl+Alt+T` | Launch **Eran Terminal** (`xterm`) |
| `Ctrl+Shift+F` | Toggle **Focus Timer** |
| `Ctrl+Shift+N` | Toggle **Quick Notes** |
| `Alt+Shift` | Toggle active XKB keyboard layout (**English** ↔ **Hindi InScript**) |
| `Alt+Tab` | Cycle open windows |

---

## Quick Start

### Prerequisites (Ubuntu 26.04 `x86_64` Compact Build)

Rootless builds (`build-eran.sh`) require no `sudo` or KVM and use staged libraries/headers from `apt-get` downloads:

- **Host Tools**: `gcc` (C11, tested on `15.2.0`), `make`, `bash`, `curl`, `dpkg-deb`, `cpio`, `zstd`, `grub-mkrescue`, `xorriso`, `busybox-static`, `depmod`, `desktop-file-utils`
- **Kernel Modules**: `/lib/modules/7.0.0-56-generic` (or matching `kernel/config`)
- **C Development Headers**: Staged into `build/dev/` from [`system/dev.packages`](system/dev.packages) via `make dev-deps` (X11, XCB, Cairo, Pixman, Pango, GLib, HarfBuzz, FriBidi, `librsvg2`, `gdk-pixbuf`, `libpng`, `libjpeg`, `freetype2`, `fontconfig`)
- **QEMU Verification**: `qemu-system-x86_64`, `qemu-img`, and `OVMF` UEFI firmware (`ovmf`)

### Build, Test & Run Workflow

```bash
# 1. Stage runtime userspace libraries (build/tools) and C -dev headers (build/dev)
make dependencies dev-deps

# 2. Validate shell scripts, GRUB configs, and strict C11 compilation (-Wall -Wextra -Werror)
make check-source

# 3. Compile C tools, native engine, desktop shell, 8 apps, and run all 9 offscreen C tests
make tools test

# 4. Build the 102 MiB hybrid BIOS + UEFI ISO and verify its SHA-256 checksum
make iso       # or `make release` to run `test`, build ISO, and verify SHA-256

# 5. Boot interactively in QEMU
make run       # Legacy BIOS (SeaBIOS)
make run-uefi  # UEFI (OVMF)
```

Artifacts written to `dist/`:
- `dist/Eran-OS-2.0-Afterglow-amd64.iso` (`102 MiB`, SHA-256 `88cb16b24c4f93e6dfc50883084797cdb05646963e001423e63fad9db8ce8796`)
- `dist/Eran-OS-2.0-Afterglow-amd64.iso.sha256`
- `dist/Eran-OS-2.0-packages.txt`
- `dist/Eran-OS-2.0-build.log`

---

## Automated Verification & CI

### Local Pure-C Test Targets

```bash
make test             # Builds & runs ./build/bin/test_c_apps (9 offscreen C suites + CLI checks)
make test-ui          # Boots QEMU BIOS diskless ISO and verifies UI & bilingual Hindi/English XKB via QMP
make test-keyboard    # Alias for make test-ui (includes XKB InScript + Alt+Shift Latin/Devanagari check)
make test-vm-offline  # Boots QEMU UEFI/BIOS, installs to virtual disk, checks Task Manager & cross-reboot persistence
make test-vm          # Full QEMU verification suite including live DHCP/DNS checks (requires outbound VM networking)
bash tests/full-stage # Validates Debian 13 staging tree, C binary links, and desktop launchers
```

`ui_vm` captures annotated screenshots in `build/ui/` (including `calc.png`, `result.png`, `device.png`, `pci.png`, `photos.png`, `updater.png`, `assistant.png`, `install.png`, `editor.png`, and `bilingual.png`) and validates direct RGB pixel regions via `libpng16`.

### GitHub Actions Workflows

- [`.github/workflows/eran-checks.yml`](.github/workflows/eran-checks.yml) — Installs C toolchain + X11/Cairo/Pango/`librsvg` dev libraries, compiles C desktop/apps (`make check-source desktop applications`), runs `make test`, and checks Debian staging (`bash tests/full-stage`) on pushes and pull requests.
- [`.github/workflows/eran-2.yml`](.github/workflows/eran-2.yml) — Manual (`workflow_dispatch`) Debian 13 (`trixie`) container `live-build` (`build.sh`) + QEMU boot screenshot verification (`vm-check.sh`).

For exact test runs, ISO hashes, and caveats, see [TEST_RESULTS.md](TEST_RESULTS.md).

---

## Two Build Editions

| Feature | Compact RAM + Installer Edition (`build-eran.sh`) | Full Debian 13 Live-Build (`build.sh`) |
|---|---|---|
| **Privileges required** | Rootless (`make iso`) | Requires `sudo` / root inside Debian 13 (`trixie`) VM or container |
| **Firmware support** | Hybrid Legacy BIOS + UEFI (`grub-mkrescue` + `BOOTX64.EFI`) | Hybrid BIOS + UEFI (`live-build` / `isolinux` + GRUB EFI) |
| **Desktop & Applications** | Pure-C11 EDE (`eran-desktop`), Files, Editor, Task Manager, Device Manager, Calculator, Photos, Assistant, Updater, Installer, Terminal | Same C11 EDE + applications, plus full [`system/packages`](system/packages) suite (Firefox ESR, VLC, PipeWire, NetworkManager, Bluetooth, `i3lock`, Synaptic) |
| **Status** | **Build Verified & VM Tested** (QEMU BIOS & UEFI, `102 MiB` ISO) | `build.sh stage` / `bash tests/full-stage` verified; full `lb build` targeted for CI ([`eran-2.yml`](.github/workflows/eran-2.yml)) |

---

## Repository Structure

```text
.
├── .github/workflows/    # GitHub Actions workflows (C builds/tests & Debian 13 live-build)
├── applications/         # .desktop metadata entries & suid/privilege launcher (eran-install-run.c)
├── boot/                 # GRUB2 configurations for compact ISO and Debian Trixie BIOS/EFI
├── demo/                 # Asset preview output directory
├── desktop/              # Street Pop SVG icon library, wallpapers, and theme assets (desktop/assets/)
├── documentation/        # Architecture specs, CI notes, and historical Milestone 7 logs
├── initramfs/            # Early-boot live init (init), installed disk finder (init-disk), switch_root init
├── kernel/               # Configured kernel version, package hash, and module indexing config
├── native/               # All Eran C11 codebases (-std=c11 -Wall -Wextra -Werror -O2)
│   ├── eran_*.c/.h       # Core engine (liberan_native.so, eran-sys CLI: calc, mem, ps, devices)
│   ├── ui/               # Street Pop X11/Cairo/Pango/librsvg toolkit & INI config (eran_ui.c, eran_cfg.c)
│   ├── desktop/          # EDE desktop shell (eran_desktop.c)
│   ├── apps/             # All 8 C11 GUI apps (files, calc, taskmgr, devmgr, photos, updater, assistant, installer)
│   ├── tools/            # C11 build/fetch utilities (eran_fetch, eran_manifest, eran_pack_theme, eran_trixie_fetch, eran_gallery)
│   └── tests/            # Pure-C test harnesses (test_c_apps, eran_vm, verify_vm_c, ui_vm_c)
├── scripts/              # POSIX sh wrappers & stagers (fetch, manifest, trixie-*, desktop, efi, stage-full-apps)
├── system/               # Xorg/JWM configs, X11 session launch scripts, compact/dev/full package lists
├── tests/                # Standalone QEMU launcher (tests/vm) and Debian staging verifier (tests/full-stage)
├── build-eran.sh         # Rootless compact hybrid BIOS+UEFI ISO builder (102 MiB output)
├── build.sh              # Privileged Debian 13 live-build orchestrator
└── Makefile              # Unified build, staging, C test, ISO, and QEMU targets
```

---

## Documentation Index

- [AGENTS.md](AGENTS.md) — C11 engineering standards, environment constraints, and agent workflow
- [ARCHITECTURE.md](ARCHITECTURE.md) — Deep dive into boot, session, UI toolkit, and system layers
- [BUILD.md](BUILD.md) — Step-by-step build instructions for compact and Debian 13 editions
- [INSTALL.md](INSTALL.md) — Live boot and dual-firmware GPT installation guide
- [DECISIONS.md](DECISIONS.md) — Technical trade-offs and architecture decision log
- [PROGRESS.md](PROGRESS.md) — Component-by-component evidence-based status table
- [TEST_RESULTS.md](TEST_RESULTS.md) — C11 offscreen, staging, and QEMU BIOS/UEFI test logs
- [HARDWARE.md](HARDWARE.md) — Driver bundle and virtual/physical hardware support matrix
- [ROADMAP.md](ROADMAP.md) — Phased development milestones
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md) — Current limitations and host constraints
- [CURRENT_TASK.md](CURRENT_TASK.md) & [NEXT_STEPS.md](NEXT_STEPS.md) — Active checkpoint summary and upcoming tasks
- [CHANGELOG.md](CHANGELOG.md), [CONTRIBUTING.md](CONTRIBUTING.md), & [SECURITY.md](SECURITY.md) — Release history, contribution rules, and security notice
