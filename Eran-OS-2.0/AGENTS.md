# Eran OS 2.0 (Afterglow) — Agent & Engineering Guide

## Project Scope
Eran OS 2.0 ("Afterglow") is an x86_64 Linux operating system distribution and custom PyQt5 desktop environment (EDE — Eran Desktop Environment) located in `Eran-OS-2.0/`.

## Ground Rules
1. **Incremental Improvement**: Never delete or regenerate working components (`build-eran.sh`, `desktop/eran.py`, `desktop/assets/`, `scripts/fetch`, `tests/vm`, etc.). Improve incrementally.
2. **Evidence-Based Status**: Only use status labels `Planned`, `In Progress`, `Implemented`, `Build Verified`, `VM Tested`, `Hardware Tested`, `Blocked`. Never claim a feature is tested unless it was executed after the latest edit and observed passing.
3. **Real Functionality Only**: Applications must read real Linux system interfaces (`/proc`, `/sys`, filesystem, `xprop`, `wmctrl`, `ip`, `wpctl`, etc.). Never fabricate system metrics or hardware results.
4. **Environment Constraints**:
   - Host runs Ubuntu 26.04.1 LTS (`x86_64`, Linux `7.0.0-38-generic`), Python 3.14.4, `qemu-system-x86_64` (TCG, no `/dev/kvm`), `xorriso`, `grub-mkrescue`, `mksquashfs`, `cpio`, `zstd`.
   - `sudo` requires interactive authentication, so root-only `live-build` (`build.sh`) cannot run locally in unattended sessions.
   - `build-eran.sh` + `scripts/fetch` build a real bootable hybrid BIOS + UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`) without root using the Ubuntu `7.0.0-56-generic` kernel and staged userspace packages in `build/tools` and `build/debs`.
   - Inside QEMU, the OS boots as `root` (PID 1) and starts `eran` (UID 1000) for the graphical session.

## Standard Workflow
1. Read `PROGRESS.md`, `CURRENT_TASK.md`, `TEST_RESULTS.md`, and `NEXT_STEPS.md`.
2. Implement the next highest-priority milestone.
3. Run offscreen unit/UI tests (`make test` / `test.py`).
4. Rebuild the ISO (`./build-eran.sh` / `make iso`).
5. Boot and verify in QEMU BIOS and/or UEFI (`tests/vm`) and inspect logs and screenshots.
6. Update `PROGRESS.md`, `TEST_RESULTS.md`, `CURRENT_TASK.md`, `KNOWN_ISSUES.md`, and `NEXT_STEPS.md`.
