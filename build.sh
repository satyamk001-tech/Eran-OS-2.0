#!/bin/bash
# Run in a clean, disposable Debian 13 amd64 VM.
set -euo pipefail
src=$(cd -- "$(dirname -- "$0")" && pwd)
mode=${1:-build}
if [[ "$mode" != stage && "$mode" != build ]]; then echo 'Usage: bash build.sh [stage|build]' >&2; exit 2; fi
if [[ "$mode" == build ]]; then
    (( EUID == 0 )) || { echo 'Run with sudo in a Debian 13 build VM.' >&2; exit 1; }
    . /etc/os-release
    [[ "$ID" == debian && "$VERSION_ID" == 13 && "$(dpkg --print-architecture)" == amd64 ]] || exit 1
    command -v lb >/dev/null || { echo 'Install live-build first.' >&2; exit 1; }
fi
mkdir -p "$src/out"
work=$(mktemp -d "$src/out/work.XXXXXXXX")
echo "Build tree: $work"
cd "$work"
if [[ "$mode" == build ]]; then
    lb config --distribution trixie --architecture amd64 --binary-image iso-hybrid \
       --archive-areas "main non-free-firmware" --parent-archive-areas "main non-free-firmware" --firmware-chroot true \
       --debian-installer live --debian-installer-gui true \
       --image-name live-image \
       --iso-volume ERAN_2_0 --iso-application "Eran OS 2.0 Afterglow" \
       --iso-publisher "Eran OS" --bootappend-live "boot=live components noroot username=eran hostname=eran quiet"
fi
root=config/includes.chroot
install -Dm644 "$src/system/packages" config/package-lists/eran.list.chroot
install -Dm644 "$src/system/developer.packages" config/package-lists/eran-development.list.chroot
install -Dm755 "$src/system/branding.hook.chroot" config/hooks/live/0900-eran.hook.chroot
install -Dm755 "$src/system/eran-session" "$root/usr/bin/eran-session"
install -Dm755 "$src/system/0029-eran-user" "$root/usr/lib/live/config/0029-eran-user"
install -Dm644 "$src/system/eran.desktop" "$root/usr/share/xsessions/eran.desktop"
install -Dm644 "$src/system/90-eran.conf" "$root/etc/lightdm/lightdm.conf.d/90-eran.conf"
install -Dm644 "$src/system/greeter.conf" "$root/etc/lightdm/lightdm-gtk-greeter.conf.d/90-eran.conf"
install -d "$root/usr/share/eran/assets" "$root/etc/skel/.config/gtk-3.0"
install -m644 "$src"/desktop/assets/* "$root/usr/share/eran/assets/"
mkdir -p "$src/build/bin"
gcc -std=c11 -Wall -Wextra -Werror -O2 "$src/native/tools/eran_pack_theme.c" "$src/native/tools/eran_sha256.c" -o "$src/build/bin/eran-pack-theme"
"$src/build/bin/eran-pack-theme" "$root/usr/share/icons" "$src/desktop/assets"
bash "$src/scripts/stage-full-apps" "$root"
cat > "$root/etc/skel/.config/gtk-3.0/settings.ini" <<'GTK'
[Settings]
gtk-application-prefer-dark-theme=true
gtk-icon-theme-name=Eran-StreetPop
gtk-font-name=Inter 10
GTK
[[ "$mode" == build ]] || exit 0
lb build 2>&1 | tee build.log
iso=live-image-amd64.hybrid.iso
test -s "$iso"
name=Eran-OS-2.0-amd64.iso
mv "$iso" "$src/out/$name"
cd "$src/out"
sha256sum "$name" > "$name.sha256"
echo "Ready: $PWD/$name"
