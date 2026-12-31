# Eran OS 2.0 Security Notes

- **Privilege Separation**: The boot process runs as `root` in early initramfs, then switches to unprivileged user `eran` (UID `1000`, or the user created during installation) for JWM, and the Eran Desktop Environment.
- **Xorg Authorization**: `system/start-ede` generates a per-session random `MIT-MAGIC-COOKIE-1` in `$XDG_RUNTIME_DIR/auth` (`0600`) and starts Xorg with `-nolisten tcp`.
- **Installer Helper (`eran-install-run`)**: In the live RAM edition, `eran-install-run` is a setuid wrapper restricted to UID `0`/`1000` that executes only the hardcoded `/usr/share/eran/applications/eran-installer/installer.py` path. It starts Python in isolated mode with a fixed environment. The GUI still runs as root on the live X server. It is removed automatically from the installed target system during disk installation.
- **TLS / HTTPS**: Bundles `/etc/ssl/certs/ca-certificates.crt` (`SSL_CERT_FILE`) for TLS verification.
- **Preview vs Session Mode**: `desktop/eran.py` disables app execution, power controls, and persistent `QSettings` writes when launched without `--eran-session`.
- **Known Limitations**: The compact RAM edition uses passwordless live-session auto-login and omits `polkit`/`i3lock` (`system/packages` includes `lxpolkit`, `polkitd`, and `i3lock` for the full Debian 13 `live-build` image).

The compact build is a VM development image. Xorg and early init run as root. Installed sessions also start automatically without password authentication. The disk installer checks kernel mount IDs, active swap and block-device holders before partitioning. These checks do not protect against every hotplug race. Do not use physical disks. The root recovery console is intended for controlled VM testing only.
