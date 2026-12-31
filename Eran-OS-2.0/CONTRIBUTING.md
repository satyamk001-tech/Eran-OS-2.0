# Contributing to Eran OS 2.0

1. Keep `Eran-OS-2.0/` self-contained and preserve working components.
2. All desktop applications must read real Linux interfaces (`/proc`, `/sys`, `/etc`, standard utilities) rather than mock or hardcoded data.
3. Run `make test` and `make iso` after any code changes.
4. For boot, initramfs, driver, or installer changes, run `make test-vm` (QEMU UEFI install & boot verification) and update `PROGRESS.md` and `TEST_RESULTS.md` with observed results.
