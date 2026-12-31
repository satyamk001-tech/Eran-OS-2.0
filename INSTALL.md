# Installing Eran OS 2.0
**Development image. Use only a disposable virtual machine with a dedicated empty virtual disk. Installation erases the selected disk. The compact image has no authenticated desktop login or production update service.**


## Live USB / Virtual Machine Boot
1. Boot `dist/Eran-OS-2.0-Afterglow-amd64.iso` in UEFI or Legacy BIOS mode.
2. Select **Try Eran OS 2.0 / Afterglow** to launch the live desktop.

## Installing to Disk (Dual UEFI + Legacy BIOS GPT)
1. Open **Applications** (or press `Ctrl+K` / `Super+Space`) and launch **Install Eran OS**.
2. Select the target disk (e.g. `/dev/vda` or `/dev/sda`), enter your username and hostname, and confirm installation.
3. The installer creates a GPT layout supporting **both UEFI and Legacy BIOS**:
   - Partition 1: 1 MiB BIOS Boot partition (`grub-bios-setup` `core.img`).
   - Partition 2: 64 MiB FAT32 EFI System Partition (`ERAN_EFI`) with `/EFI/BOOT/BOOTX64.EFI`, kernel, stage-1 initrd, and `/boot/eran-disk.cfg`.
   - Partition 3: ext4 root filesystem (`ERAN_ROOT`) containing the persistent OS and user home directory.
4. Power off or restart, detach the live ISO, and boot from the disk in either UEFI or Legacy BIOS mode.

### Automated CLI install for disposable VMs

The automated path requires an unpartitioned virtio `/dev/vda` with no recognized filesystem signature. An unrecognized signature does not prove a disk is empty. Prefer `make test-vm-offline`, which creates a fresh image. Never attach a physical disk to this test.
```sh
eran-installer --auto --disk /dev/vda --user eran --hostname eran
```

## Debian installer preview

Use the combined `trixie-installer-amd64.iso` only in a disposable VM. Booting normally opens the live session. Press **I** in the GRUB menu for the graphical installer. Attach only a newly created virtual disk for an install test. The live-only ISO has no installer. No physical installation is verified.
