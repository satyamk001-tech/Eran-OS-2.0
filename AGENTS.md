# Eran OS 2.0 (Afterglow) — Agent & Engineering Guide

## Project Scope
Eran OS 2.0 ("Afterglow") is an x86_64 Linux operating system distribution and pure C11 desktop environment (EDE — Eran Desktop Environment) built over X11, Cairo, Pango, and `librsvg`, with all build tooling, GUI apps, desktop shell, and QEMU verification harnesses implemented in C (`native/`).

## Ground Rules
1. **Incremental Improvement**: Never delete or regenerate working components (`build-eran.sh`, `native/desktop/eran_desktop.c`, `native/ui/`, `native/apps/`, `native/tools/`, `native/tests/`, `desktop/assets/`, `scripts/fetch`, `tests/vm`, etc.). Improve incrementally.
2. **Pure C11 Codebase**: Write all OS tools, desktop components, system applications, and test harnesses in C11 compiled cleanly with `-std=c11 -Wall -Wextra -Werror -O2` (POSIX `sh`/`bash` only for initramfs/live-build wrappers and GRUB configuration). Do not introduce Python or scripting runtimes into the build, runtime ISO, or tests.
3. **Evidence-Based Status**: Only use status labels `Planned`, `In Progress`, `Implemented`, `Build Verified`, `VM Tested`, `Hardware Tested`, `Blocked`. Never claim a feature is tested unless it was executed after the latest edit and observed passing.
4. **Real Functionality Only**: Applications must read real Linux system interfaces (`/proc`, `/sys`, filesystem, `xprop`, `wmctrl`, `ip`, `wpctl`, etc.). Never fabricate system metrics or hardware results.
5. **Environment Constraints**:
   - Host runs Ubuntu 26.04.1 LTS (`x86_64`, Linux `7.0.0-38-generic`), `gcc 15.2.0` with C/X11/Cairo/Pango/`librsvg` headers staged in `build/dev/` (`system/dev.packages`), `qemu-system-x86_64` (TCG, no `/dev/kvm`), `xorriso`, `grub-mkrescue`, `mksquashfs`, `cpio`, `zstd`.
   - `sudo` requires interactive authentication, so root-only `live-build` (`build.sh`) cannot run locally in unattended sessions.
   - `build-eran.sh` + `scripts/fetch` (`build/bin/eran-fetch`) build a real bootable hybrid BIOS + UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`) without root using the Ubuntu `7.0.0-56-generic` kernel, compiled C binaries (`build/bin/eran-*`), and staged shared libraries in `build/tools` and `build/debs`.
   - Inside QEMU, the OS boots as `root` (PID 1) and starts `eran` (UID 1000) for the graphical session.

## Standard Workflow
1. Read `PROGRESS.md`, `CURRENT_TASK.md`, `TEST_RESULTS.md`, and `NEXT_STEPS.md`.
2. Implement the next highest-priority C11 milestone or fix.
3. Run static checks, build tools, and offscreen C unit/UI tests (`make check-source tools test` executing `./build/bin/test_c_apps`).
4. Rebuild the compact ISO (`./build-eran.sh` / `make release`).
5. Boot and verify in QEMU BIOS and/or UEFI (`make test-vm-offline`, `make test-vm`, `make test-ui`, `tests/vm`) via `build/bin/verify_vm` and `build/bin/ui_vm`, and inspect logs and screenshots (`build/ui/`).
6. Update `PROGRESS.md`, `TEST_RESULTS.md`, `CURRENT_TASK.md`, `KNOWN_ISSUES.md`, and `NEXT_STEPS.md`.
