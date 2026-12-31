# Test Results Log

## Session Checkpoint: 2026-12-31 00:30 IST

### 1. Offscreen Test Suites (`make test`)
- **Command**: `make test` (`test.py` + `tests/test_apps.py`)
- **Result**: **PASS** (exit code 0)
- **Verified**:
  - `test.py`: all Street Pop SVG assets, `Ctrl+K`, notes, focus timer, wallpaper cycling, Settings pages, search, 27 dock configs, 8 accents, 3 clock modes, dock animation, `QSettings` persistence.
  - `tests/test_apps.py`:
    - Eran Files (`This PC`, `Trash`, restore, purge)
    - Eran Task Manager (`285 live processes`)
    - Eran Device Manager (`7 live hardware sections`)
    - Eran Calculator (safe AST eval & UI)
    - Eran Assistant (system queries, launcher, UI)
    - Eran Updater & Recovery + Eran Photos (repair, support bundle export, package table, image zoom/rotate/cycle)
    - Eran Installer GUI & helpers (`InstallerWindow`, `part_path`, `list_target_disks`)

### 2. ISO Build (`make iso`)
- **Command**: `make iso` (`bash build-eran.sh`)
- **Result**: **PASS** (exit code 0)
- **Output**: `dist/Eran-OS-2.0-Afterglow-amd64.iso` (73,268 sectors, SHA256 `c865ffc5ec8305e29ecdcdaa7f2a044174f9653b6485375f45eef596d59c2991`, `sha256sum -c` OK).

### 3. Automated 4-VM QEMU Verification (`make test-vm` -> `tests/verify_vm.py`)
- **Command**: `make test-vm`
- **Result**: **PASS** (exit code 0)
- **Verified**:
  1. **Live ISO UEFI + Networking + Virtual Disk Install**:
     - `eth0` obtained `10.0.2.15/24` via `udhcpc`, DNS `10.0.2.3`, resolved `archive.ubuntu.com`, installed GPT + UEFI + Legacy BIOS + `ext4` to `/dev/vda` (`ERAN_INSTALL_COMPLETE`).
  2. **Standalone Installed Disk UEFI Boot + Persistence Write**:
     - Booted `disk.qcow2` (no ISO) -> `ERAN_INSTALLED` -> `ERAN_EDE` (user `satyam`, UID 1000, all 10 desktop apps visible).
     - Opened Terminal via `Ctrl+Alt+T`, wrote `Desktop/persist.txt` + `sync`.
     - Opened **Eran Task Manager** via global `Super+Space` (`build/test-installed-disk.png` inspected: `13.5%` CPU, `260 / 1452 MiB`, `87 processes`, `Up 00:00:44`).
  3. **Standalone Installed Disk Legacy BIOS Boot + Cross-Reboot Persistence**:
     - Cold-booted the same `disk.qcow2` in SeaBIOS (no ISO) -> `ERAN_INSTALLED` -> `ERAN_HOME_FILES persist.txt,` -> `ERAN_EDE 1000`.
  4. **Live ISO Legacy BIOS Boot**:
     - SeaBIOS booted ISO -> `ERAN_INIT` -> `ERAN_EDE 1000`.

## Native C Engine Integration · 31 December 2026

- **ISO Build & SHA-256 (`make iso`)**: **Build Verified** — `dist/Eran-OS-2.0-Afterglow-amd64.iso` (`73,411` sectors, SHA256 `814a71f91b1dcec4247865db280d0a168c1a3ece95101bc16a192cc9ab282684`, `sha256sum -c` OK) bundling `liberan_native.so` and `/usr/bin/eran-sys` compiled with `gcc 15.2.0` (`-Wall -Wextra -Werror -O2`).
- **Source & Offscreen Suites (`make check-source desktop applications test`)**: **PASS** — `test_guards.py` (3/3), `test.py`, and `tests/test_apps.py` (including `eran_calc_eval` C parser edge cases and `native/eran-sys` CLI `calc`/`mem`/`ps`/`devices`, 277 live processes, 7 live hardware sections).
- **Debian Staging (`bash tests/full-stage`)**: **PASS** — staged `eran_native.py`, `liberan_native.so`, `eran-sys`, and validated all 6 desktop launchers.
- **Offline Virtual Disk Suite (`make test-vm-offline`)**: **PASS** — live ISO install, installed UEFI boot (`ERAN_INSTALLED` & `ERAN_EDE`), Task Manager metrics & process grid rendered via native C `/proc` scanner, Legacy BIOS boot + `ext4` cross-reboot persistence, and live ISO BIOS boot.
- **Diskless Live UI Suite (`make test-ui`)**: **PASS** — all 16 marker checks passed in QEMU BIOS (`calc`, `result` 42, `device`, `switch`, `back`, `pci`, `photos`, `zoom`, `updater`, `repair`, `assistant`, `storage`, `install`, `rescan`, `editor`, `keyboard`).

## Milestone 7 · 31 December 2026

Build host Ubuntu 26.04 x86_64, QEMU TCG, no KVM. The compact image uses the Ubuntu 7.0.0-56-generic kernel. SHA-256 is `851131b79423691f619b2914b0a9a8905d167ef66bc53f14bcc43c2ab864459d`.

- **Build Verified** — `make check-source desktop applications test`, `make iso`, checksum verification and `bash build.sh stage`. The new editor test reads back English and Devanagari UTF-8 after the initial save and a subsequent overwrite. The Task Manager test checks for its own PID in small process namespaces. A fixed-duration animation assertion now waits for completion with a bounded timeout.
- **Build Verified** — fixture tests accepted an unused synthetic disk and rejected mounted, swap-backed, read-only, undersized and layered devices. No physical disk was touched.
- **VM Tested** — live BIOS desktop, 1024 × 768, USB tablet. Calculator displayed 42 after four clicks. Alt+Tab exposed Calculator and returned to Device Manager. Selecting PCI showed the guest bridge. Photos moved from 100% to 80%. Updater opened Recovery. Assistant listed the virtual optical drive on Storage. The Photos and Recovery patches also failed to match their pre-click frames, as expected.
- **VM Tested** — UEFI live ISO serial recovery installed to a temporary 1 GiB virtio QCOW2. The first test completed the guest install, then the host hit a broken pipe closing its monitor. The unbuffered monitor retry completed installation on a newly allocated virtual disk and booted its UEFI desktop as UID 1000. Networking was disabled.
- **VM Tested** — installed BIOS reboot showed `ERAN_HOME_FILES persist.txt,` and `ERAN_EDE 1000`. The test verifies presence of the file, not its contents. The installed Task Manager frame captured only its window decoration. A separate live VM showed the populated process table.
- **VM Tested** — diskless installer displayed no hard disks after Refresh. Text Editor received “afterglow”. In a second live VM, selecting English + Hindi (InScript) and using Alt+Shift twice produced Devanagari and Latin characters in one field. QMP drove these interactions. The final reusable keyboard script was compiled and its image assertions checked against that run. It has yet to run independently from boot to exit.
- **Build Verified** — 27 positive and negative checks against captured frames passed. The original interaction run used timed snapshots for editor, keyboard, zoom and recovery. Those four assertions were added and replayed against the recorded frames. See [evidence](documentation/milestone-7/) and [frame checks](documentation/milestone-7/frames.log).
- **Build Verified** — `bash tests/full-stage` validated all six new Debian desktop launchers. The GitHub workflow was not run. No physical hardware, online package installation or secure login was tested.
- **VM Tested** — the four offline checks finished successfully, including the final fresh BIOS live ISO boot. See [boot log](documentation/milestone-7/boot.log). The disposable disk and OVMF copies were removed after the suite.
