# Current task

Eran OS 2.0 is a pure C11 (`-std=c11 -Wall -Wextra -Werror -O2`) Linux operating system distribution: build/fetch utilities (`native/tools/`), shared X11/Cairo/Pango/`librsvg`/INI toolkit (`native/ui/`), `/proc` & `/sys` hardware/process engine (`native/eran_*.c`), EDE desktop shell (`native/desktop/eran_desktop.c`), 8 GUI applications (`native/apps/`), and offscreen + QMP VM test harnesses (`native/tests/`), producing a **102 MiB** (`238,458` initrd cpio blocks) hybrid BIOS+UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`).

**Build & VM Status** — `make check-source tools test` (9 C suites in `test_c_apps`), `bash tests/full-stage`, and ISO SHA-256 verification pass after the latest edits. Prior to the Debian/CI hook edits (`system/branding.hook.chroot`, `scripts/trixie-root`, `.github/workflows/eran-checks.yml`), `make test-vm-offline` and `make test-ui` passed against the `102 MiB` compact ISO (`88cb16b2...`).

**Blocked** — the next release gate is the full Debian 13 `live-build` image. The local host runs Ubuntu, lacks root `sudo`, and has ~2.1 GiB free.

The compact ISO and SHA-256 checksum are in `dist/`. Start with [test results](TEST_RESULTS.md), [remaining work](NEXT_STEPS.md), and the [roadmap](ROADMAP.md).
