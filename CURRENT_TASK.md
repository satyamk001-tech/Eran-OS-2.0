# Current task

Eran OS 2.0 is a pure C11 (`-std=c11 -Wall -Wextra -Werror -O2`) Linux operating system distribution: build/fetch utilities (`native/tools/`), shared X11/Cairo/Pango/`librsvg`/INI toolkit (`native/ui/`), `/proc` & `/sys` hardware/process engine (`native/eran_*.c`), EDE desktop shell (`native/desktop/eran_desktop.c`), 8 GUI applications (`native/apps/`), and offscreen + QMP VM test harnesses (`native/tests/`), producing a **102 MiB** (`238,484` initrd cpio blocks) hybrid BIOS+UEFI ISO (`dist/Eran-OS-2.0-Afterglow-amd64.iso`).

**VM Tested** — The compact image passed DHCP and DNS, virtual disk installation, installed UEFI and BIOS boot, persistence and diskless BIOS startup. A runner interruption required resuming offline on the same disposable disk. The combined Debian image reached its graphical installer under BIOS, passed live desktop checks under BIOS and UEFI, and passed automated UEFI installation onto a 10 GiB in-memory `zstd`-compressed virtual disk plus disk-only UEFI reboot verification (`debian_disk_vm` -> `ERAN_DISK_VERIFIED`).

**Blocked** — The canonical privileged `live-build` run (`build.sh`) needs a Debian 13 root build environment, and physical bare-metal / BIOS-mode Debian install / interactive installed graphical login remain unverified.

The three ISO images and their SHA-256 checksums are in `dist/`. Start with [test results](TEST_RESULTS.md), [remaining work](NEXT_STEPS.md), and the [roadmap](ROADMAP.md).

## Debian development checkpoint

The current Debian installer preview adds graphical Debian Installer to the live boot choices. Consult [test evidence](documentation/installer/) and [test results](TEST_RESULTS.md) for the coverage of each image.
