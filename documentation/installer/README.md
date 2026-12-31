# Installer development evidence

The adjacent checksum files identify the three tested builds. Run each checksum check from the project's dist directory. The development images are local artifacts.

| Image | Evidence | Limits |
|---|---|---|
| Debian combined | [Installer receiving modules](modules.png), [desktop](live-desktop.png), [Calculator](live-calculator.png) | Diskless live BIOS/UEFI tested; full automated UEFI install onto 10 GiB in-memory `zstd` `nbdkit` disk + disk-only reboot verified via `debian_disk_vm` (`ERAN_DISK_VERIFIED`). BIOS disk install & interactive installed GUI remain untested. |
| Debian live-only | [Metadata checks](permissions.log) | Rebuilt to correct capabilities. Older live-only VM screenshots refer to the previous digest. |
| Compact | [Guest markers](compact.log), [Task Manager](compact-task-manager.png), [UI](compact-ui.log) | The networked installation completed, then the runner was interrupted. An offline continuation verified the same disk with both firmware types. |

The combined ISO also passed a diskless [UEFI desktop](uefi-desktop.png) and [Calculator](uefi-calculator.png) run. The graphical installer frontend was exercised under BIOS only.
