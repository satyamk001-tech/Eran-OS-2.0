# Eran OS 2.0 · Afterglow — Roadmap

Reference specification: `documentation/REQUIREMENTS.txt`.

## Phase 1 — Foundation
- [x] Select supported Linux kernel & package base (Ubuntu `7.0.0-56-generic` + Debian 13 live-build recipe in `build.sh`).
- [x] Create build scripts (`build-eran.sh`, `scripts/fetch`, `scripts/desktop`, `scripts/efi`, `scripts/bios-disk.cfg`, `scripts/manifest`, `native/tools/*.c`) and `Makefile`.
- [x] Generate real bootable hybrid BIOS + UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`).
- [x] Boot into real Linux initramfs (`initramfs/init`) and recovery console.
- [x] Bundle essential storage, HID, NLS, and network kernel modules and verify QEMU DHCP + DNS + block disk detection.

## Phase 2 — Graphical Desktop (EDE)
- [x] Pure-C X11/Cairo/Pango desktop shell (`native/desktop/eran_desktop.c`, `native/ui/eran_ui.c`) with Street Pop SVG icons (`desktop/assets/`), wallpaper engine, top bar, dock, command palette (`SIGUSR1`), focus timer, quick notes, calendar, quick settings, XKB English/Hindi switcher, and Settings panel.
- [x] Xorg (`fbdev`) + JWM window manager + `evdev` keyboard & PS/2/USB pointer support (`system/start-ede`).
- [x] Verify interactive keyboard/app launching and window switching in QEMU BIOS & UEFI.
- [x] Display resolution inspection & multi-mode switching UI (`xrandr` integration in Settings -> System).
- [ ] Full lock-screen (`i3lock` / C PAM helper) integration in RAM/installed compact edition.

## Phase 3 — Essential Applications
- [x] **Eran Files (`native/apps/files.c`)**: **This PC** (`--this-pc`), **Eran Trash** (`--trash`, freedesktop `.trashinfo` restore/purge/empty), folder navigation, **Text Editor** (`--editor`, UTF-8 save/undo), and image launch.
- [x] **Eran Photos (`native/apps/photos.c`)**: zoom, 90° rotate, folder cycling, and wallpaper setter.
- [x] **Eran Task Manager (`native/apps/taskmgr.c`)**: real `/proc` delta CPU, RAM, swap, network I/O, filterable/sortable process list, and signal termination.
- [x] **Eran Device Manager (`native/apps/devmgr.c`)**: real `/sys` & `/proc` hardware, PCI/USB, storage, network, DRM/input, kernel modules + report export.
- [x] **Eran Calculator (`native/apps/calc.c`)**: C11 calculator backed by `eran_calc_eval`.
- [x] **Eran Updater & Recovery (`native/apps/updater.c`)**: unclipped Packages & Recovery tabs, `/etc/eran-packages.txt`, threaded HTTPS `curl` check, user folder repair, config reset, and support bundle exporter.
- [x] **Eran Control Center (`native/desktop/eran_desktop.c` Settings)**: real IPv4/DNS/display status, XKB keyboard layouts, dock position/size, accents, and system app shortcuts.
- [~] **Eran Terminal, Browser, Store, Media**: `eran-terminal` (`xterm`) implemented; Firefox ESR / Synaptic / VLC configured in full Debian 13 `system/packages`.

- [x] Pure-C Text Editor launcher and XKB keyboard layout selection UI (`Eng` / `Hin` + `Alt+Shift`).
- [x] Stage compiled C desktop and app binaries in both compact and Debian profiles (`scripts/stage-full-apps`).

## Phase 4 — Hardware & Connectivity
- [x] Storage drivers (`ahci`, `nvme`, `usb-storage`, `virtio_blk`) & block device detection.
- [x] Wired/QEMU networking (`virtio_net`, `e1000`, `e1000e`, `udhcpc` DHCP, DNS via `libnss_dns`, TLS CA certs).
- [ ] Audio (`pipewire`/`alsa`), Wi-Fi (`NetworkManager`), Bluetooth (`bluez`), webcam, and bare-metal GPU DRM testing (targeted by full `build.sh` / hardware matrix).

## Phase 5 — Installation & Recovery
- [x] GRUB recovery text console & hardware diagnostics boot entries (`boot/grub.cfg`).
- [x] Virtual disk GPT partitioning (1 MiB BIOS Boot + 64 MiB FAT32 ESP + ext4 root) + pure-C graphical/CLI installer (`native/apps/installer.c`, `eran-install-run.c`).
- [x] Stage-1 disk boot (`initrd-disk.zst` + `initramfs/init-disk`), persistent `switch_root` (`initramfs/init-installed` with `tmpfs` `/tmp` and `/run`), and cross-reboot `ext4` persistence verified in **both UEFI and Legacy BIOS**.
- [x] Interactive GUI smoke tests (`native/tests/ui_vm_c.c`) for desktop, `eran-installer`, `eran-device-manager`, `eran-calculator`, `eran-photos`, `eran-updater`, `eran-ai`, `eran-files --editor`, and bilingual XKB input inside QEMU.

## Phase 6 — Advanced Features
- [x] **Eran Assistant (`native/apps/assistant.c`)**: pure-C offline system-aware assistant querying real `/proc`/`/sys`/`ip` state and launching Eran tools.
- [ ] Pure-C package management backend (`libapt-pkg` / CLI wrapper in `eran-updater` / `eran-store`), scoped C privilege-escalation helper, accessibility, and developer toolchain packaging.

## Phase 7 — Release
- [ ] Full Debian 13 `live-build` CI run, bare-metal hardware testing, and release candidate sign-off.

**VM Tested** — The Debian 13.8 live-only development ISO booted to EDE and launched Calculator in diskless BIOS and UEFI QEMU. Phase 7 still requires the full installer build, physical hardware checks and release sign-off.

## Installer development checkpoint

- **Build Verified** — Corrected GStreamer metadata in both Debian images. The combined installer includes a graphical frontend, local package indexes and GRUB packages.
- **In Progress** — The installed Debian profile includes an i3lock command, a restricted APT index refresh helper and an upgrade preview. High contrast text is available in desktop search. Compact PAM integration, an unprivileged compact installer GUI, full package transactions, physical hardware validation and release approval remain open.

**VM Tested** — The combined Debian image booted its live desktop under BIOS and UEFI, loaded graphical installer components under BIOS, and passed automated UEFI installation onto a 10 GiB in-memory `zstd`-compressed disk plus disk-only UEFI reboot (`debian_disk_vm` -> `ERAN_DISK_VERIFIED`). BIOS-mode Debian disk installation, interactive installed graphical login, physical hardware validation, and privileged `live-build` release approval remain open.
