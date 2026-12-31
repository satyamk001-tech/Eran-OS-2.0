# Next steps

1. **Blocked** — Run the full Debian 13 profile in a privileged Debian 13 `amd64` build VM (`bash tests/full-stage` and `bash build.sh`) or via GitHub Actions (`.github/workflows/eran-2.yml` and `.github/workflows/eran-checks.yml`) to verify the C/POSIX `branding.hook.chroot` and `trixie-root` pipelines end to end.
2. **Planned** — Exercise the graphical installer itself on UEFI and perform a full disposable Debian disk install. Check the installed UID, Firefox ESR, PipeWire, NetworkManager, Bluetooth, Synaptic, PAM lock and APT authorization.
3. **Planned** — Run the hardware matrix on dedicated test equipment. Compact online networking and cross-firmware persistence passed in QEMU.
4. **Planned** — Implement pure-C screen lock / PAM integration (`i3lock` / C helper) and replace direct root GUI execution of privileged operations with a scoped C privilege helper before physical deployment.
5. **Planned** — Expand pure-C unit and pixel coverage in `native/tests/` alongside C runtime UI optimizations (`native/ui/eran_ui.c`) and APT package management bindings (`eran-updater` / `eran-store`).

Use the combined ISO with a new blank disposable VM disk to verify installation, reboot, user creation, bootloader installation, file capabilities, administrator-authorized APT refresh and lock/unlock. Never attach a physical drive to this test.
