# Next steps

1. **Blocked** — run the full profile in a privileged Debian 13 amd64 build VM with sufficient scratch disk. Run `bash tests/full-stage` and the full `bash build.sh` there. The manually dispatched workflow in `.github/workflows/eran-2.yml` is another route if repository access and authorization are available. No remote run has started.
2. **Planned** — expand native C / Rust migration incrementally (e.g., install Rust toolchain once sufficient disk space is available, and migrate additional backends/apps while keeping the C ABI in `native/eran_native.h`).
2. **Planned** — verify the full image in disposable QEMU VMs, including the six additional launchers, login, Firefox, PipeWire, NetworkManager, Bluetooth and Synaptic. Keep the full-image results distinct from the compact ISO.
3. **Planned** — repeat `make test-ui test-keyboard` on the compact ISO after UI changes. Run `python3 tests/check_frames.py` and inspect failures before updating any baseline. Recheck network and DNS with `make test-vm` when outbound access is available.
4. **Planned** — address the clipped Recovery tab, installed Task Manager screenshot timing, module metadata and authenticated installed login. Retire the root GUI in favor of an authorized installer service before considering physical deployment.
