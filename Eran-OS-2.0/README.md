# Eran OS 2.0 · Afterglow

**Eran OS 2.0 ("Afterglow")** is a Linux-based desktop operating system distribution and custom PyQt5 desktop environment (EDE — Eran Desktop Environment) for `x86_64`.

## Key Components
- **Eran Kernel & Boot (`kernel/`, `boot/`, `initramfs/`, `scripts/efi`)**: Linux `7.0.0-56-generic` (`x86_64`), BusyBox initramfs + stage-1 disk boot (`initrd-disk.zst`), GRUB 2.14 hybrid BIOS & UEFI boot.
- **Eran Desktop Environment (`desktop/eran.py`, `desktop/assets/`)**: Custom PyQt5 shell over Xorg + JWM (`system/start-ede`), Street Pop SVG icon theme (`pack-theme.py`), top bar, dock, command palette (`Ctrl+K`), focus timer (`Ctrl+Shift+F`), quick notes (`Ctrl+Shift+N`), calendar, quick settings, and appearance/system settings.
- **Built-in Applications**:
  - **Eran Files (`desktop/files.py`)**: File manager with **This PC** (live block devices & mounted volumes), **Eran Trash** (freedesktop `.trashinfo` move/restore/empty), file operations, and integrated text editor.
  - **Eran Task Manager (`applications/eran-task-manager/task_manager.py`)**: Live `/proc` CPU, memory, swap, network I/O, and process management (`SIGTERM`/`SIGKILL`).
  - **Eran Device Manager (`applications/eran-device-manager/device_manager.py`)**: Live `/sys` and `/proc` hardware inventory (System/DMI, PCI, USB, Storage, Network, Display/Input, Kernel Modules) with report export.
  - **Eran Calculator (`applications/eran-calculator/calculator.py`)**: Standard & scientific AST-evaluated calculator.
  - **Eran OS Installer (`applications/eran-installer/installer.py`)**: Graphical and automated (`--auto`) GPT + UEFI + ext4 disk installer.
  - **Eran Terminal (`eran-terminal`)**: Configured `xterm` terminal wrapper.

## Quick Commands
```bash
cd Eran-OS-2.0
make test      # Run offscreen desktop & application tests
make iso       # Build dist/Eran-OS-2.0-Afterglow-amd64.iso
make test-vm   # Run automated QEMU UEFI network, disk install, and installed-boot tests
make run       # Boot ISO in QEMU (BIOS)
make run-uefi  # Boot ISO in QEMU (UEFI/OVMF)
```

For full Debian 13 `live-build` ISO instructions and GitHub Actions CI, see [documentation/UPSTREAM.md](documentation/UPSTREAM.md) and [BUILD.md](BUILD.md).

## Milestone 7

Use this development image only in a disposable VM. Installation overwrites the selected disk. See [installation limits](INSTALL.md) and [security notes](SECURITY.md).

Open **Text Editor** from Applications. In **Settings → Keyboard**, select **English + Hindi (InScript)** and press **Alt+Shift** to change languages. **Super+Space** opens the command palette across applications.

See [test evidence](TEST_RESULTS.md) and [build instructions](BUILD.md) for the diskless UI and disposable-disk suites.
