# Eran OS 2.0 Hardware Support Matrix

## Kernel & Architecture
- **Target Architecture**: `x86_64` (`amd64`)
- **Kernel (`build-eran.sh`)**: Linux `7.0.0-56-generic`

## Virtual Machine & Emulator Matrix
| Platform | Firmware | Storage | Display | Input | Network | Status |
|---|---|---|---|---|---|---|
| QEMU (`tcg`) | OVMF UEFI | VirtIO / ATAPI CD-ROM | `simpledrm` + `fbdev` | `evdev` PS/2 Kbd + Mouse | `virtio-net` + `udhcpc` | **VM Tested** |
| QEMU (`tcg`) | SeaBIOS | ATAPI CD-ROM | `simpledrm` + `fbdev` | `evdev` PS/2 Kbd + Mouse | `virtio-net` | **VM Tested** |
| VirtualBox / VMware | UEFI / BIOS | AHCI / NVMe | `fbdev` / DRM | PS/2 & USB HID | `e1000` / `e1000e` | Untested (modules bundled) |
| Physical x86_64 PC | UEFI / BIOS | AHCI / NVMe / USB | `fbdev` | PS/2 & USB HID | `e1000` / `e1000e` | Untested on bare metal |

## Bundled Kernel Modules (`scripts/desktop`)
- **Input**: `psmouse`, `hid`, `hid-generic`, `usbhid`
- **Storage**: `ahci`, `libahci`, `nvme`, `nvme-core`, `nvme-auth`, `nvme-keyring`, `hkdf`, `usb-storage`, `uas`
- **Filesystems**: `isofs`, `overlay`, `nls_iso8859-1`, `nls_utf8` (with `ext4`, `vfat`, `squashfs`, `nls_cp437` built into kernel)
- **Networking**: `e1000`, `e1000e` (with `virtio_net` built into kernel)

*Note: Wi-Fi, Bluetooth, audio (`pipewire`), and GPU DRM acceleration (`amdgpu`/`i915`/`nouveau`) are targeted by the full Debian 13 `live-build` recipe (`system/packages`, `build.sh`) and are not bundled in the compact RAM edition.*

## Debian 13.8 development media

QEMU TCG with standard VGA and a USB tablet displayed the combined image's graphical installer and the live desktop. These checks did not exercise real Wi-Fi, Bluetooth, a webcam, a physical GPU or audio hardware. The Debian live image provides kernel 6.12.117+deb13-amd64.
