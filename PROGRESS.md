# Eran OS 2.0 — Progress Tracker

Status legend: `Planned` | `In Progress` | `Implemented` | `Build Verified` | `VM Tested` | `Hardware Tested` | `Blocked`

| Component | Status | Notes |
|---|---|---|
| Build System (`Makefile`, `build-eran.sh`) | **Build Verified** | `make test`, `make iso`, `make test-vm`, `make desktop`, `make applications`, `make release` verified |
| GRUB BIOS & UEFI Hybrid Boot (`boot/grub.cfg`, `scripts/efi`, `scripts/bios-disk.cfg`) | **VM Tested** | Both UEFI (`OVMF`) and Legacy BIOS live ISO and installed disk boot to `ERAN_EDE` verified in QEMU |
| Kernel Modules & Hardware Drivers (`scripts/desktop`) | **VM Tested** | `psmouse`, `hid*`, `usbhid`, `ahci`, `nvme*`, `usb-storage`, `isofs`, `overlay`, `nls_*`, `e1000*` with `depmod` |
| Networking, DHCP & DNS (`initramfs/init`, `udhcpc.script`) | **VM Tested** | `eth0` (`10.0.2.15/24`), `/etc/resolv.conf` (`10.0.2.3`), and `socket.gethostbyname('archive.ubuntu.com')` verified in QEMU |
| EDE Desktop Shell (`desktop/eran.py`, `system/jwm.xml`, `system/start-ede`) | **VM Tested** | Offscreen `test.py` passes; dynamic UID 1000 lookup, global `Super+Space`/`Super+A`, `xrandr` display readout/switching |
| Eran Files + This PC + Eran Trash (`desktop/files.py`) | **VM Tested** | Offscreen tests pass; live VM launch verified; This PC, Trash restore/empty, copy/cut/paste/rename/properties, opens images in `eran-photos` |
| Eran Photos (`applications/eran-photos/photos.py`) | **VM Tested** | Opened Afterglow and zoomed to 80%. |
| Native C Engine (`native/`, `applications/eran_native.py`) | **VM Tested** | Compiled `liberan_native.so` + `eran-sys` CLI (`gcc -Wall -Wextra -Werror -O2`); powers Calculator, Task Manager, and Device Manager |
| Eran Task Manager (`applications/eran-task-manager/task_manager.py`) | **VM Tested** | Native C `/proc` & `statvfs` scanner (`liberan_native.so`); offscreen tests + installed UEFI VM metrics/grid verified |
| Eran Device Manager (`applications/eran-device-manager/device_manager.py`) | **VM Tested** | Native C `/sys` & `/proc` hardware scanner (`liberan_native.so`); selected PCI inventory in live desktop |
| Eran Calculator (`applications/eran-calculator/calculator.py`) | **VM Tested** | Native C recursive-descent parser (`eran_calc_eval`); clicked `7 × 6` and verified `42` in QEMU |
| Eran Assistant (`applications/eran-ai/eran_ai.py`) | **VM Tested** | Selected Storage and verified the optical drive report. |
| Eran Updater & Recovery (`applications/eran-updater/updater.py`) | **VM Tested** | Opened Packages and Recovery. No upgrades performed. |
| Eran OS Installer (`applications/eran-installer/installer.py`, `init-disk`, `init-installed`) | **VM Tested** | Offscreen GUI+helper tests pass; GPT + `grub-bios-setup` + `BOOTX64.EFI` install + UEFI & Legacy BIOS boots + `tmpfs` `/tmp` & `/run` + `ext4` cross-reboot persistence verified |
| Full Debian 13 Live-Build (`build.sh`, `system/packages`) | **Blocked** (local `sudo`) | `build.sh stage` passes; `lb build` requires root + Debian 13 VM or GitHub Actions (`eran-2.yml`) |
| Audio, Wi-Fi, Bluetooth, Browser, Store | **Planned** (RAM) / **Implemented** in staging (`system/packages`) | Configured in Debian 13 `system/packages`; omitted from compact RAM edition |

## Milestone 7

- **Build Verified** — compact image with Text Editor launcher, XKB layout controls, Noto Devanagari fonts, isolated installer startup and disk eligibility checks. The ISO checksum passed.
- **Implemented** — QMP keyboard and tablet tests, portable offscreen process assertion, temporary VM storage and offline installation checks.
- **VM Tested** — live mouse and keyboard testing, Calculator, Device Manager, Photos, Updater, Assistant, installer rescan and Text Editor. Booted the newly installed disk under UEFI and BIOS and found `persist.txt` on the second boot.
- **Build Verified** — Debian staging only. Six native app launchers and executable links validated. Full privileged image build remains blocked.
- **VM Tested** — English / Hindi XKB selection with Alt+Shift switching in both directions. A separate live Task Manager run populated the process table.
- **VM Tested** — four offline checks passed on the rebuilt image. [Boot evidence](documentation/milestone-7/boot.log) and [interaction evidence](documentation/milestone-7/frames.log) are saved outside the build cache.
