# Next steps

1. **Blocked** — Run the full Debian 13 profile in a privileged Debian 13 `amd64` build VM (`bash tests/full-stage` and `bash build.sh`) or via GitHub Actions (`.github/workflows/eran-2.yml` and `.github/workflows/eran-checks.yml`) to verify the C/POSIX `branding.hook.chroot` and `trixie-root` pipelines end to end.
2. **Planned** — Boot and verify the full Debian 13 ISO in disposable QEMU VMs, checking all compiled C `eran-*` binaries, non-root login, Firefox ESR, PipeWire, NetworkManager, Bluetooth, and Synaptic. Keep full-image results distinct from the compact ISO.
3. **Planned** — Run online networking/DNS verification (`make test-vm` via `build/bin/verify_vm`), standalone keyboard verification (`make test-keyboard`), and physical bare-metal UEFI/BIOS hardware tests.
4. **Planned** — Implement pure-C screen lock / PAM integration (`i3lock` / C helper) and replace direct root GUI execution of privileged operations with a scoped C privilege helper before physical deployment.
5. **Planned** — Expand pure-C unit and pixel coverage in `native/tests/` alongside C runtime UI optimizations (`native/ui/eran_ui.c`) and APT package management bindings (`eran-updater` / `eran-store`).
