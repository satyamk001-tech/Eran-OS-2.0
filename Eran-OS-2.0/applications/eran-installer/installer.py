#!/usr/bin/python3
"""Eran OS 2.0 Installer — Graphical & automated disk installer."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

BOOT_ASSETS = Path('/usr/share/eran/boot')


def list_target_disks():
    """Return list of (dev_path, size_bytes, model) for installable disks."""
    disks = []
    sys_blk = Path('/sys/block')
    if not sys_blk.exists():
        return disks
    for dev in sorted(sys_blk.iterdir()):
        name = dev.name
        if name.startswith(('loop', 'ram', 'sr', 'fd', 'dm-', 'md')):
            continue
        try:
            sectors = int((dev / 'size').read_text().strip())
        except OSError:
            continue
        if sectors <= 0:
            continue
        model = 'Virtual/Disk Drive'
        for cand in (dev / 'device/model', dev / 'device/name'):
            if cand.exists():
                txt = cand.read_text(errors='replace').strip()
                if txt:
                    model = txt
                    break
        disks.append((f'/dev/{name}', sectors * 512, model))
    return disks


def part_path(disk: str, num: int) -> str:
    return f'{disk}p{num}' if disk[-1].isdigit() else f'{disk}{num}'


def run_step(cmd, log_fn, input_text=None):
    log_fn(f'+ {" ".join(cmd)}')
    res = subprocess.run(cmd, input=input_text, text=True, capture_output=True)
    if res.stdout.strip():
        log_fn(res.stdout.strip())
    if res.stderr.strip():
        log_fn(res.stderr.strip())
    if res.returncode != 0:
        raise RuntimeError(f'Command failed ({res.returncode}): {" ".join(cmd)}')


def validate_target(disk, sys_block=Path('/sys/block'), proc=Path('/proc')):
    """Reject stale selections, active filesystems, swap and layered storage."""
    name = Path(disk).name
    if not re.fullmatch(r'/dev/(?:[sv]d[a-z]+|nvme[0-9]+n[0-9]+|mmcblk[0-9]+)', disk):
        raise ValueError('Select a whole disk from the installer list.')
    device = sys_block / name
    if (device / 'ro').read_text().strip() != '0':
        raise ValueError('The selected disk is read only.')
    if int((device / 'size').read_text()) < 2**21:
        raise ValueError('A disk of at least 1 GiB is required.')
    members = [device] + [p.parent for p in device.glob('*/partition')]
    ids = {(p / 'dev').read_text().strip() for p in members}
    mounted = {line.split()[2] for line in (proc/'self/mountinfo').read_text().splitlines()}
    swap = {line.split()[0] for line in (proc/'swaps').read_text().splitlines()[1:]}
    if ids & mounted or any('/dev/'+p.name in swap or any((p/'holders').iterdir()) for p in members):
        raise ValueError('Target is in use. Choose an unused disk.')

def install_to_disk(disk: str, username: str = 'eran', hostname: str = 'eran', log_fn=print):
    if os.geteuid() != 0:
        raise PermissionError('Installer must run as root to partition and format disks.')
    if not Path(disk).exists():
        raise FileNotFoundError(f'Target disk not found: {disk}')
    validate_target(disk)
    if username in ('root','tty') or not re.fullmatch(r'[a-z_][a-z0-9_-]{0,30}', username):
        raise ValueError(f'Invalid username: {username}')
    if not re.fullmatch(r'[a-zA-Z0-9-]{1,63}', hostname):
        raise ValueError(f'Invalid hostname: {hostname}')

    for req in (BOOT_ASSETS / 'bootx64.efi', BOOT_ASSETS / 'vmlinuz', BOOT_ASSETS / 'initrd.zst', BOOT_ASSETS / 'init-installed'):
        if not req.exists():
            raise FileNotFoundError(f'Missing installer boot asset: {req}')

    p_efi = part_path(disk, 2)
    p_root = part_path(disk, 3)
    target = Path('/mnt/eran_target')

    log_fn(f'Partitioning {disk} (GPT: 1 MiB BIOS boot + 64 MiB EFI + ext4 root)...')
    run_step(['/usr/sbin/sfdisk', '--wipe', 'always', '--wipe-partitions', 'always', disk],
             log_fn, input_text='label: gpt\nsize=1M, type=21686148-6449-6E6F-744E-656564454649\nsize=64M, type=U\ntype=L\n')
    subprocess.run(['partprobe', disk], stderr=subprocess.DEVNULL)
    for _ in range(20):
        if Path(p_efi).exists() and Path(p_root).exists():
            break
        time.sleep(0.25)
    if not Path(p_efi).exists() or not Path(p_root).exists():
        raise RuntimeError(f'Partition nodes {p_efi} / {p_root} did not appear')

    log_fn(f'Formatting {p_efi} (FAT32) and {p_root} (ext4)...')
    run_step(['mkdosfs', '-F', '32', '-n', 'ERAN_EFI', p_efi], log_fn)
    run_step(['/usr/sbin/mke2fs', '-t', 'ext4', '-F', '-L', 'ERAN_ROOT', p_root], log_fn)

    target.mkdir(parents=True, exist_ok=True)
    run_step(['mount', '-t', 'ext4', p_root, str(target)], log_fn)
    try:
        subprocess.run(['modprobe', 'nls_iso8859-1'], stderr=subprocess.DEVNULL)
        esp = target / 'boot/efi'
        esp.mkdir(parents=True, exist_ok=True)
        run_step(['mount', '-t', 'vfat', p_efi, str(esp)], log_fn)

        log_fn('Copying Eran OS 2.0 system files to root partition...')
        for d in ('proc', 'sys', 'dev', 'run', 'tmp', 'mnt', 'boot', 'var/log', 'var/run'):
            (target / d).mkdir(parents=True, exist_ok=True)
        os.chmod(target / 'tmp', 0o1777)

        for top in ('bin', 'sbin', 'usr', 'lib', 'lib64', 'etc', 'root', 'home'):
            src = Path('/') / top
            if src.exists():
                run_step(['cp', '-a', str(src), str(target) + '/'], log_fn)

        # Clean live-only files & configure installed identity
        for stale in (
            target / 'usr/bin/eran-install-run',
            target / 'usr/share/applications/Install Eran OS.desktop',
        ):
            if stale.exists():
                stale.unlink()

        (target / 'etc/hostname').write_text(hostname + '\n')
        (target / 'etc/hosts').write_text(f'127.0.0.1 localhost {hostname}\n::1 localhost {hostname}\n')
        (target / 'etc/os-release').write_text('PRETTY_NAME="Eran OS 2.0 (Afterglow)"\nNAME="Eran OS"\nVERSION="2.0"\n')
        (target / 'etc/fstab').write_text(
            'LABEL=ERAN_ROOT  /          ext4  defaults,rw  0  1\n'
            'LABEL=ERAN_EFI   /boot/efi  vfat  defaults     0  2\n'
        )

        if username != 'eran':
            passwd_lines = [l for l in (target / 'etc/passwd').read_text().splitlines() if not l.startswith('eran:')]
            passwd_lines.append(f'{username}:x:1000:1000:{username}:/home/{username}:/bin/sh')
            (target / 'etc/passwd').write_text('\n'.join(passwd_lines) + '\n')
            grp_lines = [l for l in (target / 'etc/group').read_text().splitlines() if not l.startswith('eran:')]
            grp_lines.append(f'{username}:x:1000:')
            (target / 'etc/group').write_text('\n'.join(grp_lines) + '\n')
            home_user = target / 'home' / username
            if (target / 'home/eran').exists() and not home_user.exists():
                shutil.move(str(target / 'home/eran'), str(home_user))
            home_user.mkdir(parents=True, exist_ok=True)
            for root_p, dirs, files in os.walk(home_user):
                os.chown(root_p, 1000, 1000)
                for fn in files:
                    os.chown(os.path.join(root_p, fn), 1000, 1000)

        init_dst = target / 'sbin/init'
        if init_dst.exists() or init_dst.is_symlink():
            init_dst.unlink()
        shutil.copy2(BOOT_ASSETS / 'init-installed', init_dst)
        os.chmod(init_dst, 0o755)

        log_fn('Installing Eran Boot Manager (UEFI GRUB) onto EFI System Partition...')
        (esp / 'EFI/BOOT').mkdir(parents=True, exist_ok=True)
        (esp / 'boot').mkdir(parents=True, exist_ok=True)
        shutil.copy2(BOOT_ASSETS / 'bootx64.efi', esp / 'EFI/BOOT/BOOTX64.EFI')
        shutil.copy2(BOOT_ASSETS / 'vmlinuz', esp / 'boot/eran')
        shutil.copy2(BOOT_ASSETS / 'initrd.zst', esp / 'boot/initrd.zst')
        (esp / 'boot/eran-disk.cfg').write_text(
            'set timeout=3\n'
            'set default=0\n'
            'set color_normal=light-gray/black\n'
            'set color_highlight=black/light-cyan\n'
            'menuentry "Eran OS 2.0  /  Afterglow (Installed)" {\n'
            '    set gfxpayload=1024x768x32,auto\n'
            '    linux /boot/eran noapic quiet console=ttyS0,115200 console=tty0 root=LABEL=ERAN_ROOT desktop\n'
            '    initrd /boot/initrd.zst\n'
            '}\n'
            'menuentry "Eran OS 2.0  /  Recovery Console" {\n'
            '    linux /boot/eran noapic quiet console=ttyS0,115200 console=tty0 root=LABEL=ERAN_ROOT\n'
            '    initrd /boot/initrd.zst\n'
            '}\n'
            'menuentry "Restart" {\n reboot\n}\n'
            'menuentry "Shut down" {\n halt\n}\n'
        )
        bios_dir = BOOT_ASSETS / 'i386-pc'
        if Path('/usr/sbin/grub-bios-setup').exists() and (bios_dir / 'core.img').exists():
            log_fn('Installing Eran Boot Manager (Legacy BIOS MBR/GPT)...')
            grub_dir = target / 'boot/grub'
            grub_dir.mkdir(parents=True, exist_ok=True)
            shutil.copy2(bios_dir / 'boot.img', grub_dir / 'boot.img')
            shutil.copy2(bios_dir / 'core.img', grub_dir / 'core.img')
            (grub_dir / 'device.map').write_text(f'(hd0)\t{disk}\n')
            run_step([
                '/usr/sbin/grub-bios-setup',
                '-d', str(grub_dir),
                '-m', str(grub_dir / 'device.map'),
                '-b', 'boot.img', '-c', 'core.img', disk
            ], log_fn)
        run_step(['sync'], log_fn)
    finally:
        subprocess.run(['umount', str(target / 'boot/efi')], stderr=subprocess.DEVNULL)
        subprocess.run(['umount', str(target)], stderr=subprocess.DEVNULL)
    log_fn('ERAN_INSTALL_COMPLETE')


def create_installer_window():
    from PyQt5.QtCore import Qt, QThread, pyqtSignal
    from PyQt5.QtGui import QIcon, QFont
    from PyQt5.QtWidgets import (
        QMainWindow, QWidget, QVBoxLayout, QHBoxLayout, QLabel,
        QComboBox, QLineEdit, QPushButton, QPlainTextEdit, QMessageBox, QFrame
    )

    STYLE = """
    QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; font-size: 13px; }
    QFrame#card { background: #1c2036; border: 1px solid #2e3452; border-radius: 12px; }
    QLabel#title { font-size: 20px; font-weight: 700; }
    QLabel#sub { color: #aeb6d6; font-size: 12px; }
    QLineEdit, QComboBox { background: #202641; border: 1px solid #394260; border-radius: 8px; padding: 8px; color: #ffffff; }
    QPushButton { background: #2c3354; border: 0; border-radius: 9px; padding: 9px 16px; font-weight: 600; color: #ffffff; }
    QPushButton:hover { background: #3b446e; }
    QPushButton#primary { background: #da542a; }
    QPushButton#primary:hover { background: #eb6338; }
    QPlainTextEdit { background: #191d31; border: 1px solid #2e3452; border-radius: 10px; padding: 10px; color: #dce3ff; }
    """

    class Worker(QThread):
        line = pyqtSignal(str)
        done = pyqtSignal(bool, str)

        def __init__(self, disk, user, host):
            super().__init__()
            self.disk, self.user, self.host = disk, user, host

        def run(self):
            try:
                install_to_disk(self.disk, self.user, self.host, self.line.emit)
                self.done.emit(True, 'Installation completed successfully. Remove the live media and restart.')
            except Exception as e:
                self.done.emit(False, str(e))

    class InstallerWindow(QMainWindow):
        def __init__(self):
            super().__init__()
            self.setWindowTitle('Install Eran OS 2.0')
            self.resize(680, 520)
            icon_p = Path('/usr/share/eran/assets/eran.svg')
            if not icon_p.exists():
                icon_p = Path(__file__).resolve().parents[2] / 'desktop/assets/eran.svg'
            if icon_p.exists():
                self.setWindowIcon(QIcon(str(icon_p)))
            self.setStyleSheet(STYLE)

            central = QWidget()
            self.setCentralWidget(central)
            root = QVBoxLayout(central)
            root.setContentsMargins(18, 18, 18, 18)
            root.setSpacing(12)

            title = QLabel('Install Eran OS 2.0 · Afterglow')
            title.setObjectName('title')
            sub = QLabel('Partition target disk (BIOS + UEFI GPT + ext4), copy OS image, and install Eran Boot.')
            sub.setObjectName('sub')
            root.addWidget(title)
            root.addWidget(sub)

            card = QFrame()
            card.setObjectName('card')
            cl = QVBoxLayout(card)
            cl.setContentsMargins(14, 14, 14, 14)
            cl.setSpacing(10)

            d_row = QHBoxLayout()
            d_row.addWidget(QLabel('Target Disk:'))
            self.disk_box = QComboBox()
            self.reload_disks()
            d_row.addWidget(self.disk_box, 1)
            ref = QPushButton('Refresh')
            ref.clicked.connect(self.reload_disks)
            d_row.addWidget(ref)
            cl.addLayout(d_row)

            u_row = QHBoxLayout()
            u_row.addWidget(QLabel('Username:'))
            self.user_edit = QLineEdit('eran')
            u_row.addWidget(self.user_edit, 1)
            u_row.addWidget(QLabel('Hostname:'))
            self.host_edit = QLineEdit('eran')
            u_row.addWidget(self.host_edit, 1)
            cl.addLayout(u_row)
            root.addWidget(card)

            self.log = QPlainTextEdit()
            self.log.setReadOnly(True)
            self.log.setFont(QFont('DejaVu Sans Mono', 9))
            root.addWidget(self.log, 1)

            act = QHBoxLayout()
            act.addStretch()
            self.install_btn = QPushButton('Install Eran OS 2.0')
            self.install_btn.setObjectName('primary')
            self.install_btn.clicked.connect(self.start_install)
            act.addWidget(self.install_btn)
            root.addLayout(act)

        def reload_disks(self):
            self.disk_box.clear()
            disks = list_target_disks()
            for dev, sz, model in disks:
                self.disk_box.addItem(f'{dev} — {sz / (1024**3):.2f} GiB ({model})', dev)
            if not disks:
                self.disk_box.addItem('No target hard disks detected', '')

        def start_install(self):
            disk = self.disk_box.currentData()
            if not disk:
                QMessageBox.warning(self, 'Install Eran OS', 'No installable target disk detected.')
                return
            user = self.user_edit.text().strip() or 'eran'
            host = self.host_edit.text().strip() or 'eran'
            if QMessageBox.warning(
                self, 'Erase Disk & Install',
                f'All existing data on {disk} will be erased and replaced with Eran OS 2.0.\nContinue?',
                QMessageBox.Yes | QMessageBox.No, QMessageBox.No
            ) != QMessageBox.Yes:
                return
            self.install_btn.setEnabled(False)
            self.log.clear()
            self.worker = Worker(disk, user, host)
            self.worker.line.connect(self.log.appendPlainText)
            self.worker.done.connect(self.finished)
            self.worker.start()

        def finished(self, ok, msg):
            self.install_btn.setEnabled(True)
            (QMessageBox.information if ok else QMessageBox.warning)(self, 'Eran Installer', msg)

    return InstallerWindow()


def launch_gui():
    from PyQt5.QtWidgets import QApplication
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    w = create_installer_window()
    w.show()
    sys.exit(app.exec_())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Eran OS 2.0 Installer')
    parser.add_argument('--auto', action='store_true', help='Run non-interactive disk install')
    parser.add_argument('--disk', help='Target disk device (e.g. /dev/vda)')
    parser.add_argument('--user', default='eran', help='Primary username')
    parser.add_argument('--hostname', default='eran', help='System hostname')
    args = parser.parse_args()
    if args.auto:
        if not args.disk:
            sys.exit('--disk is required with --auto')
        if args.disk != '/dev/vda' or not Path('/sys/block/vda/device/driver').resolve().name == 'virtio_blk':
            sys.exit('Automated installation is restricted to a blank virtio test disk.')
        if any(Path('/sys/block/vda').glob('*/partition')) or subprocess.run(
                ['/usr/sbin/blkid', '-p', args.disk],capture_output=True).returncode != 2:
            sys.exit('Refusing automated installation on partitioned or recognized media.')
        install_to_disk(args.disk, args.user, args.hostname)
    else:
        launch_gui()
