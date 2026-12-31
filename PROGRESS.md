# Eran OS 2.0 — Progress Tracker

Status legend: `Planned` | `In Progress` | `Implemented` | `Build Verified` | `VM Tested` | `Hardware Tested` | `Blocked`

| Component | Status | Notes |
|---|---|---|
| Build System (`Makefile`, `build-eran.sh`, `native/tools/`) | **Build Verified** | Pure-C tools (`eran_fetch`, `eran_manifest`, `eran_pack_theme`, `eran_trixie_fetch`, `eran-gallery`) + POSIX `sh` wrappers (`scripts/fetch`, `scripts/manifest`, `scripts/trixie-fetch`, `scripts/trixie-root`) verified; 102 MiB compact ISO built & SHA-256 verified |
| GRUB BIOS & UEFI Hybrid Boot (`boot/grub.cfg`, `scripts/efi`, `scripts/bios-disk.cfg`) | **VM Tested** | Both UEFI (`OVMF`) and Legacy BIOS live ISO and installed disk boot to `ERAN_EDE` verified in QEMU |
| Kernel Modules & Hardware Drivers (`scripts/desktop`) | **VM Tested** | `psmouse`, `hid*`, `usbhid`, `ahci`, `nvme*`, `usb-storage`, `isofs`, `overlay`, `nls_*`, `e1000*` with `depmod` |
| Networking, DHCP & DNS (`initramfs/init`, `udhcpc.script`) | **VM Tested** (Milestone 6) / Offline verified (Milestone 9) | Prior `make test-vm` verified DHCP `10.0.2.15/24` & DNS `10.0.2.3`; Milestone 9 ISO verified via `make test-vm-offline` |
| EDE Desktop Shell (`native/desktop/eran_desktop.c`, `native/ui/`, `system/jwm.xml`, `system/start-ede`) | **VM Tested** | Pure C11 X11/Cairo/Pango/`librsvg` desktop shell (`eran-desktop`); command palette (`SIGUSR1`), dock, wallpaper, XKB English/Hindi switcher, calendar, focus timer, quick notes |
| Eran Files + This PC + Eran Trash + Text Editor (`native/apps/files.c`) | **VM Tested** | Pure C11 `eran-files` (`--this-pc`, `--trash`, `--editor`); freedesktop `.trashinfo` move/restore/purge & UTF-8 English/Devanagari editor verified offscreen and in QEMU |
| Eran Photos (`native/apps/photos.c`) | **VM Tested** | Pure C11 `eran-photos`; SVG/PNG/JPEG viewer, zoom, 90° rotate, directory cycle, wallpaper setter verified offscreen and in QEMU |
| Native C Engine & UI Toolkit (`native/`, `native/ui/eran_ui.c`, `native/ui/eran_cfg.c`) | **VM Tested** | Compiled with `gcc 15.2.0` (`-std=c11 -Wall -Wextra -Werror -O2`); `liberan_native.so`, `eran-sys`, INI config, and shared X11/Cairo/Pango widget toolkit |
| Eran Task Manager (`native/apps/taskmgr.c`) | **VM Tested** | Pure C11 `eran-task-manager`; `/proc` & `statvfs` metrics, delta CPU, filter/sort/signal guard verified offscreen and in installed UEFI QEMU boot |
| Eran Device Manager (`native/apps/devmgr.c`) | **VM Tested** | Pure C11 `eran-device-manager`; 7 live hardware sections + `lspci`/`ip`/`xrandr` + report export verified offscreen and in QEMU |
| Eran Calculator (`native/apps/calc.c`) | **VM Tested** | Pure C11 `eran-calculator`; recursive-descent parser (`eran_calc_eval`) clicked `7 × 6 = 42` in QEMU |
| Eran Assistant (`native/apps/assistant.c`) | **VM Tested** | Pure C11 `eran-ai`; live `/proc`/`/sys`/`ip` diagnostics and Storage optical drive query verified in QEMU |
| Eran Updater & Recovery (`native/apps/updater.c`) | **VM Tested** | Pure C11 `eran-updater`; unclipped Packages & Recovery tabs, `/etc/eran-packages.txt`, threaded HTTPS `curl` check, user repair & support bundle verified in QEMU |
| Eran OS Installer (`native/apps/installer.c`, `eran-install-run.c`, `init-disk`, `init-installed`) | **VM Tested** | Pure C11 `eran-installer`; target disk eligibility guards, GPT + `grub-bios-setup` + `BOOTX64.EFI` install, UEFI & Legacy BIOS boots + `ext4` `persist.txt` verified in QEMU |
| Full Debian 13 Live-Build (`build.sh`, `system/packages`) | **Blocked** (local `sudo`) | `bash tests/full-stage` passes with staged C binaries; `lb build` requires root + Debian 13 VM or GitHub Actions (`eran-2.yml`) |
| Audio, Wi-Fi, Bluetooth, Browser, Store | **Planned** (RAM) / **Implemented** in staging (`system/packages`) | Configured in Debian 13 `system/packages`; omitted from compact RAM edition |

## Milestone 8 & 9 — Pure C11 Architecture (`native/`)

- **Implemented** — End-to-end pure C11 stack compiled with `gcc 15.2.0` (`-std=c11 -Wall -Wextra -Werror -O2`): build/fetch/manifest/theme tools (`native/tools/*.c`), shared X11/Cairo/Pango/`librsvg`/INI toolkit (`native/ui/eran_ui.c`, `native/ui/eran_cfg.c`), `/proc` & `/sys` system engine (`native/eran_*.c`), desktop shell (`native/desktop/eran_desktop.c`), 8 GUI apps (`native/apps/*.c`), and offscreen + QMP VM test suites (`native/tests/*.c`) with POSIX `sh` wrappers.
- **Build Verified** — `make check-source tools test` (all 9 suites in `./build/bin/test_c_apps`), `bash tests/full-stage`, `eran-gallery` SVG asset sheet, and `dist/Eran-OS-2.0-Afterglow-amd64.iso` (`102 MiB`, `238,458` initrd cpio blocks, SHA-256 `88cb16b24c4f93e6dfc50883084797cdb05646963e001423e63fad9db8ce8796`).
- **VM Tested** — Pure-C QMP harnesses `verify_vm --offline` and `ui_vm` verified boot, disk install, UEFI & Legacy BIOS persistence (`persist.txt`), Task Manager process grid, Calculator, Device Manager, Photos, unclipped Updater & Recovery tabs, Assistant, Installer disk guards, Text Editor, and XKB English/Hindi `Alt+Shift` switching in QEMU.

## Debian live development checkpoint

- **Build Verified** — The signed Debian 13 plan selected 841 packages. The C downloader verified all 841. The isolated build uses only these archives, excluding 13 stale files from a previous profile.
- **Build Verified** — The unprivileged Debian live-only build is separate from the full installer. The compact ISO checksum still matches the recorded 102 MiB artifact.
- **Build Verified** — Debian 13.8 live ISO built locally without host root. The 862 MiB development image contains BIOS and UEFI boot entries. SHA-256 verification passed. No Debian installer is included.
- **VM Tested** — `make test-trixie-uefi` booted the Debian live image in diskless OVMF QEMU. The panel appeared at 1280×800 and a QMP dock click opened Calculator. See [screenshots](documentation/debian-live/).
- **VM Tested** — The isolated BIOS retry passed the desktop and Calculator checks at 1280×800. See the subsequent checkpoint for the GStreamer fix.

## Debian installer and permissions checkpoint

- **Build Verified** — The live-only and combined ISO files both preserve Debian's exact GStreamer PTP helper capability set. The builder checks the source package and its maintainer script, compares the binary and reads back the SquashFS metadata in each ISO. The previous live-only ISO failed this check.
- **Build Verified** — Verified 426 Debian Installer modules and 31 additional Debian packages. The combined image includes 380 modules after excluding the older kernel ABI. The installer uses the graphical Debian 13 frontend, live-installer, a local GRUB pool and a live root with its boot files.
- **VM Tested** — In a diskless BIOS QEMU guest with networking disabled, pressing I in GRUB launched the graphical installer and loaded components from the disc. [Evidence](documentation/installer/modules.png).
- **Implemented** — The Debian updater reads dpkg and previews APT upgrades. Only installed sessions offer an admin-authorized index refresh. Installed Debian sessions with i3lock can search for Lock screen. High contrast text is available through desktop search.
- **VM Tested** — The combined Debian image's default BIOS live entry reached the 1280×800 desktop and opened Calculator via a QMP dock click.
- **Build Verified** — The privileged Debian profile stages developer packages for compiling the desktop. An isolated APT simulation resolved the dependency set. The privileged ISO build remains blocked.
- **VM Tested** — Compact DHCP, DNS, virtual disk install, installed UEFI desktop, Task Manager and BIOS cross-reboot persistence passed across an interrupted test and a resumed run on the same disk.
- **VM Tested** — The rebuilt compact ISO also reached the desktop during a separate diskless BIOS boot.
- **VM Tested** — The compact C UI harness passed all eight QMP groups, including English/Hindi keyboard switching.
- **VM Tested** — The combined image's default live entry also passed desktop and Calculator checks under OVMF. [Current evidence](documentation/installer/README.md).
- **VM Tested** — `debian_disk_vm` (`make test-debian-install`) completed a full automated UEFI Debian installation onto a 10 GiB in-memory `zstd`-compressed `nbdkit` virtio disk (using `virtio-scsi-pci` CD-ROM, isolated `restrict=on` NIC, and private preseed initrd, leaving the ISO unchanged), then booted `/dev/vda` via `\EFI\eran\shimx64.efi` -> GRUB 2.12 -> Linux `6.12.117+deb13-amd64` without the ISO and verified `ERAN_DISK_VERIFIED` (`uid=1000(testuser)`, `ID=eran`, `gst-ptp-helper` capabilities, `dpkg --audit`).
- **Blocked** — The privileged `live-build` (`build.sh`) pipeline, physical bare-metal hardware, and interactive graphical login on the installed Debian system remain unverified.
