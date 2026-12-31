#!/bin/bash
# Read-only, diskless VM. The captured frame requires visual inspection.
set -euo pipefail
cd "$(dirname "$0")/out"
sha256sum -c Eran-OS-2.0-amd64.iso.sha256
{ sleep 10; echo 'sendkey ret'; sleep "${BOOT_WAIT:-200}"; echo 'screendump boot.png -f png'; sleep 2; echo quit; } |
    timeout 600 qemu-system-x86_64 -machine accel=tcg -cpu max -smp 2 -m 3072 \
    -nic none -vga std -display none -monitor stdio -no-reboot \
    -boot d -cdrom Eran-OS-2.0-amd64.iso
test -s boot.png
