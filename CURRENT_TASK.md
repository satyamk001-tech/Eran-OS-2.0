# Current task

Eran OS 2.0 is a pure C11 (`-std=c11 -Wall -Wextra -Werror -O2`) Linux operating system distribution: build/fetch utilities (`native/tools/`), shared X11/Cairo/Pango/`librsvg`/INI toolkit (`native/ui/`), `/proc` & `/sys` hardware/process engine (`native/eran_*.c`), EDE desktop shell (`native/desktop/eran_desktop.c`), 8 GUI applications (`native/apps/`), and offscreen + QMP VM test harnesses (`native/tests/`), producing a **102 MiB** (`238,484` initrd cpio blocks) hybrid BIOS+UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`).

**VM Tested** — The compact image passed DHCP and DNS, virtual disk installation, installed UEFI and BIOS boot, persistence and diskless BIOS startup. A runner interruption required resuming offline on the same disposable disk. The combined Debian image reached its graphical installer under BIOS and the live desktop under BIOS and UEFI.

**Blocked** — A full Debian disk install and reboot need more storage. The canonical privileged live-build run needs a Debian 13 build environment.

The three ISO images and their SHA-256 checksums are in `dist/`. Start with [test results](TEST_RESULTS.md), [remaining work](NEXT_STEPS.md), and the [roadmap](ROADMAP.md).

## Debian development checkpoint

The current Debian installer preview adds graphical Debian Installer to the live boot choices. Consult [test evidence](documentation/installer/) and [test results](TEST_RESULTS.md) for the coverage of each image.
