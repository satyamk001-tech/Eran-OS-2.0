# Eran OS 2.0 · Afterglow

A developer preview of the Eran desktop and an amd64 Linux distribution build.
Keep the Eran-OS-2.0 directory at your repository root. The companion file
.github/workflows/eran-2.yml goes inside the repository's existing .github/workflows
directory. The workflow is manual and does not change any other build.

![Eran desktop preview](Eran-Desktop.png)

## Afterglow interface

Click Search or press Ctrl + K while the desktop has focus. Type a command or app name, move with the arrow keys and press Enter. The palette also lets you switch wallpapers.

- Ctrl + Shift + F opens Focus. Choose 5, 15, 25 or 50 minutes. The timer runs while the panel is closed and stops when the desktop exits.
- Ctrl + Shift + N opens Quick notes. The installed session saves one plain-text note in local settings. The windowed preview keeps it in memory.
- Press Escape to close panels. Click the two arrows on the top bar to cycle scenes.

For a browser-only demo, run `python3 demo/pack.py` and open `out/Eran-Afterglow.html`. It works offline with embedded assets. The browser dock opens local preview tools. Browser shortcuts may take precedence, so use the on-screen buttons if needed. The browser note is stored separately and can be exported as a text file.



Click the clock for the calendar or the Eran mark for Settings. In Appearance, select Afterglow, Alpine or Horizon, pick your own wallpaper, choose an accent and set the clock to 12-hour, 24-hour or hidden. In Dock, choose a position and icon size. Hover over an icon to enlarge it.

![Appearance panel](Eran-Settings.png)

## Try the desktop first

On Debian 13 with a graphical session, open a terminal in Eran-OS-2.0 and run

```sh
sudo apt update
sudo apt install python3-pyqt5 python3-pyqt5.qtsvg python3-gi gir1.2-glib-2.0 fonts-inter
sh preview.sh
```

The preview is a regular window. It reads your local application list. App launches,
power operations, sound changes and saved preferences are disabled in this mode.
Try Applications, Windows, the clock, the sliders and Eran Settings. Press Escape
to dismiss a panel. Close the window to exit.

## Build with GitHub Actions

1. Extract the archive. Copy Eran-OS-2.0 and the new workflow file into your checkout.
   Enable hidden files to see .github. Keep any other workflows already present.
2. Commit those two paths. Put the workflow on your default branch to enable manual runs.
3. Select **Actions → Eran OS 2.0 ISO → Run workflow**. Use a trusted revision.
   The build needs a privileged container on a disposable GitHub-hosted Linux runner.
4. Download and extract the Eran-OS-2.0-amd64 artifact after the build step.
   The workflow also attempts to capture the VM screen. Inspect the image to check
   whether the desktop appeared. A captured frame alone does not establish a successful boot.

## Build locally

Use a fresh Debian 13 amd64 VM with internet, 4 GB RAM and about 35 GB free.
The live-build process mounts filesystems and needs root. Run these commands
inside Eran-OS-2.0 in the build VM.

```sh
sudo apt update
sudo apt install live-build debootstrap xorriso isolinux syslinux-common squashfs-tools dosfstools mtools ca-certificates debian-archive-keyring
sudo bash build.sh
cd out
sha256sum -c Eran-OS-2.0-amd64.iso.sha256
```

The build fetches current signed Debian packages, including hardware firmware.
Each run creates a new out/work.* directory with logs and intermediate files.
Use a fresh build VM for another run if disk space is limited.

## First boot

Use a disposable VirtualBox VM, Linux / Debian 64-bit, 2 CPUs, 4 GB RAM,
VMSVGA graphics and 128 MB video memory. Attach the ISO as optical media.
Start with the live entry and no virtual hard drive. Verify the Eran session,
window switching, terminal, files, network, audio and display resizing.
If the greeter appears, select Eran Desktop. For an installation test attach
only a blank virtual disk to a separate VM and choose the installer in the boot
menu. Confirm it boots from the disk after removing the ISO.

For a diskless automated capture install qemu-system-x86 and run
`bash vm-check.sh` in Eran-OS-2.0 after building. Check out/boot.png.

## What runs inside the image

- Debian 13 Linux, APT, systemd, LightDM and Xorg supply the system base.
- The custom Python/Qt shell owns the wallpaper, panel, dock, window list,
  calendar, application search, quick settings, power menu and preferences.
  Xfwm4 handles compositing, window frames and Alt + Tab.
- Use the network icon to open NetworkManager's text interface. The sound icon
  opens pavucontrol. The sliders menu provides volume and device shortcuts.
- The pinned apps are Thunar, Firefox ESR, Xfce Terminal, Mousepad, Ristretto and VLC.
  Search Applications for Synaptic to manage packages.
- Installed accounts save preferences in ~/.config/Eran/Desktop.conf. Wallpaper
  paths must remain accessible. The live session is temporary.
- APT supplies base package updates. Updates to the Eran shell require a new build
  or manually replacing the shell files in /usr/share/eran. An Eran update
  repository and independent package signing are outside this preview.

## Development and test status

Run `/usr/bin/python3 test.py` with the preview dependencies to test without a display.
Run `bash build.sh stage` to prepare the file tree without root or downloads.
The desktop tests and staging were run offscreen. The ISO build, boot, installer,
user login, device controls and hardware support still require testing. The shell
targets a single primary display. Some boot and installer screens retain Debian
branding. Do not install this preview on a computer containing important data.


## Street Pop icons

The native shell, dock and offline demo use the SVG masters in desktop/assets. The calendar number is drawn at runtime. Run node design.mjs to regenerate the full-color artwork. Run /usr/bin/python3 demo/gallery.py to render the gallery.

Run python3 pack-theme.py out to generate a Linux icon theme. Copy the resulting Eran-StreetPop directory to ~/.local/share/icons/ and select Eran Street Pop in your desktop appearance settings. The ISO build stages it automatically. Matching desktop icon names get custom artwork. Other system icons inherit Papirus Dark, Adwaita or hicolor. Programs using internal artwork can retain their own icons.
