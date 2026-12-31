# Eran OS 2.0 Architecture

## System Layers
1. **Boot & Firmware (`boot/grub.cfg`, `scripts/efi`)**:
   - Hybrid ISO supports Legacy BIOS (`grub-mkrescue` + `i386-pc`) and UEFI (`bootx64.efi` standalone GRUB).
   - Installed GPT disks boot via UEFI EFI System Partition (`/EFI/BOOT/BOOTX64.EFI`, `/boot/eran-disk.cfg`, `/boot/eran`, `/boot/initrd.zst`).
2. **Kernel & Initramfs (`kernel/config`, `initramfs/`)**:
   - Linux `7.0.0-56-generic` (`x86_64`).
   - `initramfs/init` boots the live RAM edition, loads storage/input/network kernel modules via `depmod`/`modprobe`, initializes loopback and DHCP (`udhcpc`), and starts EDE.
   - `initramfs/init-disk` boots installed systems, locates `LABEL=ERAN_ROOT` via `blkid`, mounts ext4, and executes `switch_root` to `/sbin/init` (`initramfs/init-installed`).
3. **Display & Session (`system/start-ede`, `system/jwm.xml`)**:
   - Xorg (`fbdev` over `simpledrm`), `evdev` input drivers for keyboards and PS/2 / USB pointers, `jwm` window manager, and `eran.py --eran-session`.
4. **Eran Desktop Environment (`desktop/eran.py`, `desktop/assets/`)**:
   - Single-process PyQt5 desktop shell owning wallpaper, top panel, dock, window switcher (`wmctrl`), launcher (`Gio.AppInfo`), command palette, focus timer, quick notes, calendar, and settings (`QSettings`).
5. **Applications (`desktop/files.py`, `applications/`)**:
   - `eran-files` (File manager, This PC, Eran Trash, text editor)
   - `eran-task-manager` (`/proc` system & process monitor)
   - `eran-device-manager` (`/sys` & `/proc` hardware diagnostics)
   - `eran-calculator` (AST-based standard & scientific calculator)
   - `eran-installer` (GPT + UEFI + ext4 disk installer)
