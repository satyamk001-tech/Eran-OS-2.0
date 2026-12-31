# Eran OS 2.0 Security Notes

- **Privilege Separation**: The boot process runs as `root` in early initramfs, then switches to unprivileged user `eran` (UID `1000`, or the user created during installation) for JWM, and the Eran Desktop Environment.
- **Xorg Authorization**: `system/start-ede` generates a per-session random `MIT-MAGIC-COOKIE-1` in `$XDG_RUNTIME_DIR/auth` (`0600`) and starts Xorg with `-nolisten tcp`.
- **Compact installer** — The live setuid launcher accepts UID 0 or 1000, sets a fixed environment and runs the C executable at `/usr/bin/eran-installer`. Its GUI runs as root. The launcher is removed from installed compact systems. Do not deploy it on physical machines.
- **TLS / HTTPS**: Bundles `/etc/ssl/certs/ca-certificates.crt` (`SSL_CERT_FILE`) for TLS verification.
- **Known Limitations**: The compact RAM edition uses passwordless live-session auto-login and omits `polkit`/`i3lock` (`system/packages` includes `lxpolkit`, `polkitd`, and `i3lock` for the full Debian 13 `live-build` image).

The compact build is a VM development image. Xorg and early init run as root. Installed sessions also start automatically without password authentication. The disk installer checks kernel mount IDs, active swap and block-device holders before partitioning. These checks do not protect against every hotplug race. Do not use physical disks. The root recovery console is intended for controlled VM testing only.

## Debian development images

Debian live sessions have a locked password. The command palette hides the i3lock action on live media. In the installed Debian profile, i3lock uses the distribution's PAM configuration. Verify password unlock before deployment.

The index refresh helper has no setuid bit. The updater requests authorization using `pkexec`. The helper checks root credentials, rejects extra arguments and live media, resets the working directory, supplies a fixed environment and executes only the absolute APT update command. The unprivileged preview runs a simulated upgrade against cached indexes. This does not implement package installation or removal.

Both Debian images carry the capability set requested by the packaged GStreamer PTP helper, scoped to that binary. The privileged Debian build and signing pipeline, full installed-session tests, physical devices and end-to-end security review remain outstanding.
