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

## Debian 13 live-only development checkpoint

- **Build Verified** — Debian InRelease and package index verification passed. The native C fetcher reported 841 of 841 verified archives. The compact ISO passed its existing SHA-256 check.
- **Build Verified** — `make check-source tools test` and `bash tests/full-stage` passed. All nine offscreen suites passed with restricted host netlink and display access. The staging test checks seven native app binaries, the terminal link, JPEG linkage, launcher validation and exclusion of the compact disk helper.
- **Build Verified** — The temporary Debian 13 root reported 841 installed packages. The package audit, APT dependency check, branding hook and boot module checks passed. During kernel setup fakeroot printed 20 payload warnings. Metadata preservation still needs checking.
- **Build Verified** — `dist/Eran-OS-2.0-Afterglow-trixie-live-amd64.iso` has 441026 sectors and SHA-256 `244f7034771b13c8c1889e49de70286f2ca3aa74f1995f631e966f887dd7c1dc`. Xorriso reported BIOS and UEFI entries. SquashFS inspection confirmed root ownership, shadow and gshadow 0640 group 42, sudo 4755, D-Bus helper 4754 group 997, utempter 2755 group 43 and desktop 0755. This sample does not verify every extended attribute.
- **VM Tested** — `make test-trixie-uefi` exited 0. The diskless guest reached LightDM and the [Eran desktop](documentation/debian-live/uefi-desktop.png). A simulated click opened [Calculator](documentation/debian-live/uefi-calculator.png). This test used no NIC and did not exercise installation, hardware acceleration or Secure Boot.
- **Blocked** — `unsquashfs -s` showed zero extended attribute IDs. The GStreamer PTP helper's expected capabilities did not survive packaging. See [known issues](KNOWN_ISSUES.md).
- **VM Tested** — After the first BIOS process terminated with exit 143, a separate `make test-trixie` run exited 0. The [desktop](documentation/debian-live/bios-desktop.png) and [Calculator](documentation/debian-live/bios-calculator.png) appeared at 1280×800. Both firmware tests used the same Debian image.

## Installer development checkpoint

- **Build Verified** — All nine C suites and Debian staging passed, including live dpkg queries, APT plan parsing, disabled live refresh, policy helper argument rejection, and high contrast preference persistence. Authenticated refresh and PAM unlock were not exercised.
- **Build Verified** — Both new ISO images passed SHA-256 and exact PTP capability read-back. Checksums and screenshots are in [installer evidence](documentation/installer/).
- **VM Tested** — The graphical installer opened and read local modules with no NIC or target drive. No installed Debian boot, partitioning or persistence result is implied.
- **VM Tested** — `make test-installer-live` exited 0 with the combined SHA-256 `196cd8b569b09d166459caf2a13f25b165924b48ebebcff7c73c8c014cc08dc4`. The BIOS guest displayed the [1280×800 desktop](documentation/installer/live-desktop.png) and opened [Calculator](documentation/installer/live-calculator.png) via the dock. The corrected standalone live ISO passed metadata and checksum verification. Its earlier UEFI run applies to the prior digest.
- **Build Verified** — The compact ISO built under strict C11 settings using temporary build storage. The 238484-block initramfs and ISO checksum are recorded in the local build log. The privileged profile's developer package list passed staging and an isolated APT simulation resolving 94 additional packages including `libc6-dev` and `build-essential`. These development headers are not included in the current rootless images.
- **VM Tested** — Compact ISO `074be2c1f9caf64a44c6c95e4b60e6f7c83505edcf19e768c4711b69f48c1a2b` obtained an IPv4 lease, resolved archive.ubuntu.com and installed to a new 1 GiB qcow2 disk. The original online runner exited 143 during reboot. After qemu-img check found no errors, the same C boot checks resumed offline on the same disk. UEFI reached the desktop and rendered [Task Manager](documentation/installer/compact-task-manager.png). BIOS found persist.txt and reached the desktop as UID 1000. [Guest markers](documentation/installer/compact.log).
- **VM Tested** — The resumed C checks exited 0 after the compact live ISO also reached `ERAN_INIT` and `ERAN_EDE` under BIOS. The compact Xorg log reported missing GLX and D-Bus support. The installed UEFI and BIOS checks ran offline after the online install.
- **VM Tested** — `make test-ui` on the compact SHA-256 `074be2c1…` exited 0. [All eight checks](documentation/installer/compact-ui.log) passed, including recovery and keyboard switching.
- **VM Tested** — `make test-installer-live-uefi` passed against the combined image under OVMF. The menu exposed the graphical installer and defaulted to the [live desktop](documentation/installer/uefi-desktop.png). The [Calculator](documentation/installer/uefi-calculator.png) launched via QMP at 1280×800. The installer frontend itself was exercised under BIOS only.
- **VM Tested (`debian_disk_vm` / `make test-debian-install`)** — `build/bin/debian_disk_vm` exited `0` (`PASS Debian install and disk-only reboot`) against `dist/Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso` (`196cd8b569b09d166459caf2a13f25b165924b48ebebcff7c73c8c014cc08dc4`) using an in-memory 10 GiB `zstd`-compressed `nbdkit` virtio disk, `virtio-scsi-pci` CD-ROM, an isolated `-nic user,restrict=on,model=virtio-net-pci` NIC for `netcfg-static`, and a private preseed initrd (`tests/debian-vm/preseed.cfg`, locked `testuser`, ISO unchanged). OVMF then booted `/dev/vda` without installation media via `\EFI\eran\shimx64.efi` and GRUB 2.12 (`Eran OS GNU/Linux`, Linux `6.12.117+deb13-amd64`), and `eran-verify.service` logged `ERAN_DISK_STARTED`, `/dev/vda2 ext4`, `uid=1000(testuser)`, `ID=eran`, `gst-ptp-helper cap_net_bind_service,cap_net_admin,cap_sys_nice=ep`, and `ERAN_DISK_VERIFIED` (`build/di-test/install.log`, `build/di-test/reboot.log`). Note: early boot logged `fsck: error 2 (No such file or directory) while executing fsck.ext4 for /dev/vda2` (exit status 8). Physical hardware, BIOS-mode Debian disk install, and interactive graphical session after reboot were not exercised.
