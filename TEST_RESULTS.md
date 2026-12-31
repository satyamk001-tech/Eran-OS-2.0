# Test Results Log

## C11 Architecture & Verification · 31 December 2026

Pure C11 stack (`gcc 15.2.0`, `-std=c11 -Wall -Wextra -Werror -O2`) over X11, Cairo, Pango, `librsvg`, `libpng16`, and `libjpeg`, with POSIX `sh` wrappers: build tools (`eran_fetch`, `eran_manifest`, `eran_pack_theme`, `eran_trixie_fetch`, `eran-gallery`), UI toolkit (`eran_ui.c`, `eran_cfg.c`), `/proc` & `/sys` engine (`native/eran_*.c`), desktop shell (`eran-desktop`), 8 C apps (`eran-files`, `eran-calculator`, `eran-task-manager`, `eran-device-manager`, `eran-photos`, `eran-updater`, `eran-ai`, `eran-installer`), and pure-C test suites (`test_c_apps`, `verify_vm`, `ui_vm`).

- **Build Verified (`make check-source tools test`, `bash tests/full-stage`, `sha256sum -c`)** — latest run after all C, shell, and CI edits:
  - `make check-source`: `bash -n` / `sh -n` / `grub-script-check` / `cc -Wall -Wextra -Werror -fsyntax-only` across all C targets: **PASS**.
  - `make tools test` (`./build/bin/test_c_apps`): **PASS** — all 9 offscreen C suites passed (Calculator GUI & parser, Device Manager 7 live sections, Task Manager 253 live procs, Photos, Updater & Recovery, Assistant, Installer GUI & target guards against 1 host disk, Files/Trash/Restore/UTF-8 Editor, Desktop Settings/Dock/Focus/Keyboard/Preview & `eran-sys` CLI).
  - `bash tests/full-stage`: **PASS** — `PASS Debian staging, application links and launchers`.
  - ISO artifact: `dist/Eran-OS-2.0-Afterglow-amd64.iso` (**102M**, `238458` initrd cpio blocks), SHA-256 `88cb16b24c4f93e6dfc50883084797cdb05646963e001423e63fad9db8ce8796` (`sha256sum -c`: OK).
- **VM Tested (`make test-vm-offline` via `build/bin/verify_vm --offline`)** on compact ISO `88cb16b2...`: **PASS** (exit code 0):
  - `SKIP: networking (--offline)` (outbound networking/DNS was not exercised in this offline run).
  - `PASS: Live ISO virtual disk installation succeeded`
  - `PASS: Task Manager metrics and process grid rendered`
  - `PASS: Installed virtual disk UEFI boot reached ERAN_INSTALLED & ERAN_EDE`
  - `PASS: Installed virtual disk Legacy BIOS boot + ext4 cross-reboot persistence verified`
  - `PASS: Live ISO BIOS boot reached ERAN_INIT & ERAN_EDE`
- **VM Tested (`make test-ui` via `build/bin/ui_vm`)** on compact ISO `88cb16b2...`: **PASS** (exit code 0):
  - Verified synchronous QMP `input-send-event` keyboard/tablet input and direct RGB/pixel assertions across `build/ui/`: `Desktop ready`, `PASS UI Calculator` (`7 × 6 = 42`), `PASS UI Device Manager & Alt+Tab`, `PASS UI Photos`, `PASS UI Updater & Recovery` (unclipped `Packages` and `Recovery` tabs + package table in `build/ui/updater.png`), `PASS UI Assistant`, `PASS UI Installer`, `PASS UI Text Editor`, and `PASS UI Bilingual Keyboard (XKB InScript + Alt+Shift)` (`कतस klm` in `build/ui/bilingual.png`).
- **Not Tested in This Checkpoint**: Online QEMU DHCP/DNS (`make test-vm`), physical bare-metal hardware, USB flashing, and privileged Debian 13 `live-build` (`build.sh` / GitHub Actions CI).

---

## Historical Checkpoints (Pre-Full-C Migration)

### Native C Engine Integration · 31 December 2026
- Built `liberan_native.so` and `/usr/bin/eran-sys` (`gcc 15.2.0 -Wall -Wextra -Werror -O2`) backing Calculator, Task Manager (277 live processes), and Device Manager (7 live hardware sections); verified on ISO `814a71f91b1dcec4247865db280d0a168c1a3ece95101bc16a192cc9ab282684` via `make test-vm-offline` and `make test-ui`.

### Milestone 7 · 31 December 2026
- Verified ISO `851131b79423691f619b2914b0a9a8905d167ef66bc53f14bcc43c2ab864459d` in QEMU BIOS/UEFI offline checks and 27 QMP frame checks; historical artifacts archived under [evidence](documentation/milestone-7/), [boot log](documentation/milestone-7/boot.log), and [frame checks](documentation/milestone-7/frames.log).

### Early Virtual Disk & Networking Checkpoint · 2026-12-31 00:30 IST
- Verified ISO `c865ffc5ec8305e29ecdcdaa7f2a044174f9653b6485375f45eef596d59c2991` across 4 QEMU VMs including `eth0` (`10.0.2.15/24`) DHCP, DNS (`10.0.2.3`), virtual disk GPT+UEFI+BIOS install, `ext4` `persist.txt` persistence, and live BIOS boot.
