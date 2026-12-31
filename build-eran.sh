#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p dist build/debs
exec > >(tee dist/Eran-OS-2.0-build.log) 2>&1
source kernel/config
export PATH="$PWD/build/tools/usr/bin:$PATH"
test "$(uname -m)" = x86_64
test "$(df -Pm .|tail -1|awk '{print $4}')" -gt 600
for t in cpio zstd grub-mkrescue xorriso mformat busybox; do command -v "$t"; done
pkg=/var/cache/apt/archives/$DEB
if ! test -r "$pkg"; then
    pkg=build/debs/$DEB
    test -f "$pkg" || (cd build/debs; apt-get download "linux-image-$K")
fi
echo "$HASH  $pkg" | sha256sum -c
dpkg-deb -x "$pkg" build/kernel

# Build UEFI standalone GRUB image, BIOS core.img, and stage-1 disk boot initramfs first
mkdir -p build/grub
ln -sfn /usr/lib/grub/i386-pc build/grub/i386-pc
ln -sfn "$PWD/build/tools/usr/lib/grub/x86_64-efi" build/grub/x86_64-efi
grub-mkstandalone -O x86_64-efi -d build/grub/x86_64-efi --locales="" --fonts="" -o build/bootx64.efi "boot/grub/grub.cfg=scripts/efi"
grub-mkimage -O i386-pc -d /usr/lib/grub/i386-pc -p "(hd0,gpt2)/boot" -c scripts/bios-disk.cfg -o build/core.img \
    biosdisk part_gpt part_msdos fat ext2 search search_fs_file normal configfile linux all_video gfxterm reboot halt echo test

d=build/disk-initrd
rm -rf "$d"
mkdir -p "$d"/{bin,sbin,usr/bin,usr/sbin,usr/lib/x86_64-linux-gnu,lib64,dev,proc,sys,mnt/root}
ln -s usr/lib "$d/lib"
install /bin/busybox "$d/bin/"
ln -s busybox "$d/bin/sh"
install initramfs/init-disk "$d/init"
cp -L /lib64/ld-linux* "$d/lib64/"
cp -L /usr/sbin/blkid "$d/usr/sbin/"
for lib in $(ldd /usr/sbin/blkid | awk '/=> / {print $3}'); do cp -L "$lib" "$d/usr/lib/x86_64-linux-gnu/"; done
mod_src="/lib/modules/$K"
mod_dst="$d/lib/modules/$K"
for mod in \
    kernel/drivers/ata/libahci.ko.zst \
    kernel/drivers/ata/ahci.ko.zst \
    kernel/crypto/hkdf.ko.zst \
    kernel/drivers/nvme/common/nvme-keyring.ko.zst \
    kernel/drivers/nvme/common/nvme-auth.ko.zst \
    kernel/drivers/nvme/host/nvme-core.ko.zst \
    kernel/drivers/nvme/host/nvme.ko.zst \
    kernel/drivers/usb/storage/usb-storage.ko.zst \
    kernel/drivers/usb/storage/uas.ko.zst
do
    if test -f "$mod_src/$mod"; then
        out_mod="$mod_dst/${mod%.zst}"
        mkdir -p "$(dirname "$out_mod")"
        zstd -dc "$mod_src/$mod" > "$out_mod"
    fi
done
bash scripts/module-index "$d"
(cd "$d"; find . -print0 | sort -z | cpio --null -o -H newc --owner=0:0 | zstd -T3 -3 > ../initrd-disk.zst)
rm -rf "$d"

r=build/root
rm -rf build/root build/iso
mkdir -p "$r"/{bin,sbin,usr/bin,usr/sbin,etc,dev,proc,sys,run,tmp,root,home/eran,var/log} build/iso/boot/grub
chmod 1777 "$r/tmp"
install /bin/busybox "$r/bin/"
ln -s busybox "$r/bin/sh"
install initramfs/init "$r/init"
cp build/kernel/boot/vmlinuz-* build/iso/boot/eran
cp boot/grub.cfg build/iso/boot/grub/
dpkg-query -W busybox-static >dist/Eran-OS-2.0-packages.txt
dpkg-deb -W "$pkg" >>dist/Eran-OS-2.0-packages.txt
if [[ ${1:-desktop} == desktop ]]; then bash scripts/desktop; fi
(cd "$r"; find . -print0 | sort -z | cpio --null -o -H newc --owner=0:0 | zstd -T3 -3 > ../iso/boot/ram.zst)
iso=Eran-OS-2.0-Afterglow-amd64.iso
truncate -s 16M build/efi.img
mformat -i build/efi.img ::
mmd -i build/efi.img ::EFI ::EFI/BOOT
mcopy -i build/efi.img build/bootx64.efi ::EFI/BOOT/
grub-mkrescue -d /usr/lib/grub/i386-pc -o "dist/$iso" build/iso -volid ERAN_OS -append_partition 2 0xef build/efi.img -eltorito-alt-boot -e --interval:appended_partition_2:all:: -no-emul-boot
(cd dist; sha256sum "$iso" |tee "$iso.sha256")
