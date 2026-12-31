# Changelog

## 2.0.0-afterglow (In Development)
- Added `Makefile` with `dependencies`, `configure`, `kernel`, `bootloader`, `desktop`, `applications`, `rootfs`, `iso`, `test`, `test-vm`, `run`, `run-uefi`, `clean`, and `release` targets.
- Added persistent checkpoint documentation (`AGENTS.md`, `ROADMAP.md`, `PROGRESS.md`, `CURRENT_TASK.md`, `DECISIONS.md`, `KNOWN_ISSUES.md`, `TEST_RESULTS.md`, `NEXT_STEPS.md`).
- Bundled kernel modules (`psmouse`, `hid`, `hid-generic`, `usbhid`, `ahci`, `libahci`, `nvme*`, `hkdf`, `usb-storage`, `uas`, `isofs`, `overlay`, `nls_iso8859-1`, `nls_utf8`, `e1000`, `e1000e`) with `depmod` metadata.
- Added DHCP (`udhcpc`) and DNS (`libnss_dns`, `libnss_files`, `/etc/nsswitch.conf`) + TLS CA bundle support.
- Upgraded `desktop/files.py` (Eran Files) with **This PC**, **Eran Trash** (freedesktop Trash + restore/empty), Copy/Cut/Paste/Rename/Properties, image opening in `eran-photos`, and Afterglow dark styling.
- Added `applications/eran-photos` (zoom, rotate, folder cycling, wallpaper preference).
- Added `applications/eran-task-manager` (`/proc` live CPU, memory, network, and process manager).
- Added `applications/eran-device-manager` (`/sys` & `/proc` hardware diagnostics and report exporter).
- Added `applications/eran-calculator` (AST-evaluated standard & scientific calculator).
- Added `applications/eran-updater` (package manifest viewer, HTTPS mirror check, user folder repair, config reset, support bundle export).
- Added `applications/eran-ai` (offline system-aware Eran Assistant).
- Added `applications/eran-installer`, `initramfs/init-disk`, `initramfs/init-installed` (with ephemeral `tmpfs` `/tmp` & `/run` across reboots), and `scripts/bios-disk.cfg` for dual UEFI + Legacy BIOS GPT + ext4 disk installation and boot.
- Added global `Super+Space` / `Super+A` shortcuts via JWM + `eran.py` signal IPC, direct commandline app launching + `gio-launch-desktop`, and `xrandr` display status/resolution controls in Settings.

## Milestone 7

- Added Text Editor launch from Applications, XKB keyboard preferences and Devanagari fonts to the compact desktop.
- Hardened installer startup and target checks. Removed automatic unmounting of active target volumes.
- Added offline disposable-disk tests and diskless visual interaction tests. Added source validation workflow.

## Debian 13.8 live development image

- Isolated the active Debian package plan from old downloads and reused verified archives.
- Included native Assistant and Updater launchers, connected the terminal shortcut to XFCE Terminal and corrected JPEG linkage.
- Added diskless C11 BIOS and OVMF checks for the desktop and Calculator. The privileged installer remains a separate build.

## Debian installer and packaging

- Preserved Debian's GStreamer PTP capabilities and added a regression check against the SquashFS inside both ISOs.
- Built an offline installer package pool and added the graphical Debian Installer to a separate combined image.
- Added local APT upgrade previews, a restricted index refresh helper and an installed Debian lock-screen command.
- Added persistent high contrast text and expanded the desktop application list. The compact test now requires a successful guest IP and DNS check when networking is enabled.
