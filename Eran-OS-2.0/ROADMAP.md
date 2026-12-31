# Eran OS 2.0 · Afterglow — Roadmap

Reference specification: `documentation/REQUIREMENTS.txt`.

## Phase 1 — Foundation
- [x] Select supported Linux kernel & package base (Ubuntu `7.0.0-56-generic` + Debian 13 live-build recipe in `build.sh`).
- [x] Create build scripts (`build-eran.sh`, `scripts/fetch`, `scripts/desktop`, `scripts/efi`, `scripts/bios-disk.cfg`, `scripts/manifest`) and `Makefile`.
- [x] Generate real bootable hybrid BIOS + UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`).
- [x] Boot into real Linux initramfs (`initramfs/init`) and recovery console.
- [x] Bundle essential storage, HID, NLS, and network kernel modules and verify QEMU DHCP + DNS + block disk detection.

## Phase 2 — Graphical Desktop (EDE)
- [x] Custom PyQt5 desktop shell (`desktop/eran.py`) with Street Pop SVG icons (`desktop/assets/`), wallpaper engine, top bar, dock, command palette (`Ctrl+K` / `Super+Space`), focus timer (`Ctrl+Shift+F`), quick notes (`Ctrl+Shift+N`), calendar, quick settings, and settings app.
- [x] Xorg (`fbdev`) + JWM window manager + `evdev` keyboard & PS/2/USB pointer support (`system/start-ede`).
- [x] Verify interactive keyboard/app launching and window switching in QEMU BIOS & UEFI.
- [x] Display resolution inspection & multi-mode switching UI (`xrandr` integration in Settings -> System).
- [ ] Full lock-screen (`i3lock` / PAM) integration in RAM/installed compact edition.

## Phase 3 — Essential Applications
- [x] **Eran Files (`desktop/files.py`)**: **This PC** (live drives/capacity), **Eran Trash** (freedesktop `.trashinfo` restore/empty), Copy/Cut/Paste/Rename/Properties, text editor, and image launch.
- [x] **Eran Photos (`applications/eran-photos/photos.py`)**: zoom, rotate, folder cycling, and wallpaper setter.
- [x] **Eran Task Manager (`applications/eran-task-manager`)**: real `/proc` CPU, RAM, swap, network I/O, process list, and signal termination.
- [x] **Eran Device Manager (`applications/eran-device-manager`)**: real `/sys` & `/proc` hardware, PCI/USB, storage, network, DRM/input, kernel modules + report export.
- [x] **Eran Calculator (`applications/eran-calculator`)**: standalone AST-evaluated PyQt5 calculator.
- [x] **Eran Updater & Recovery (`applications/eran-updater`)**: package manifest viewer (`/etc/eran-packages.txt`), HTTPS mirror check, user folder repair, config reset, and support bundle exporter.
- [x] **Eran Control Center (`desktop/eran.py` Settings)**: real IPv4/DNS/display status and system app shortcuts.
- [~] **Eran Terminal, Browser, Store, Media**: `eran-terminal` (`xterm`) implemented; Firefox ESR / Synaptic / VLC configured in full Debian 13 `system/packages`.

- [x] Compact Text Editor launcher and keyboard layout selection UI.
- [x] Stage six native launchers in the Debian profile.

## Phase 4 — Hardware & Connectivity
- [x] Storage drivers (`ahci`, `nvme`, `usb-storage`, `virtio_blk`) & block device detection.
- [x] Wired/QEMU networking (`virtio_net`, `e1000`, `e1000e`, `udhcpc` DHCP, DNS via `libnss_dns`, TLS CA certs).
- [ ] Audio (`pipewire`/`alsa`), Wi-Fi (`NetworkManager`), Bluetooth (`bluez`), webcam, and bare-metal GPU DRM testing (targeted by full `build.sh` / hardware matrix).

## Phase 5 — Installation & Recovery
- [x] GRUB recovery text console & hardware diagnostics boot entries (`boot/grub.cfg`).
- [x] Virtual disk GPT partitioning (1 MiB BIOS Boot + 64 MiB FAT32 ESP + ext4 root) + Eran OS graphical/CLI installer (`applications/eran-installer`).
- [x] Stage-1 disk boot (`initrd-disk.zst` + `initramfs/init-disk`), persistent `switch_root` (`initramfs/init-installed` with `tmpfs` `/tmp` and `/run`), and cross-reboot `ext4` persistence verified in **both UEFI and Legacy BIOS**.
- [x] Interactive GUI smoke tests (installer rescan only, with no disk) for `eran-installer`, `eran-device-manager`, `eran-calculator`, `eran-photos`, `eran-updater`, and `eran-ai` inside QEMU.

## Phase 6 — Advanced Features
- [x] **Eran Assistant (`applications/eran-ai`)**: offline system-aware assistant querying real `/proc`/`/sys`/`ip` state and launching Eran tools.
- [ ] Developer toolchain packaging, cloud sync, accessibility, and full APT package upgrade execution in `eran-store` / `eran-updater`.

## Phase 7 — Release
- [ ] Full Debian 13 `live-build` CI run, bare-metal hardware testing, and release candidate sign-off.
