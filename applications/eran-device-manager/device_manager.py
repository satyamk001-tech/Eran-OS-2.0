#!/usr/bin/python3
"""Eran Device Manager — Real Linux hardware & driver diagnostics."""
import os
import platform
import subprocess
import sys
from pathlib import Path
from PyQt5.QtCore import Qt
from PyQt5.QtGui import QIcon, QFont
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
    QListWidget, QPlainTextEdit, QPushButton, QLabel, QFileDialog, QMessageBox
)

STYLE = """
QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; font-size: 13px; }
QListWidget { background: #1b2036; border: 1px solid #303654; border-radius: 10px; padding: 6px; outline: none; }
QListWidget::item { padding: 10px 12px; border-radius: 8px; }
QListWidget::item:selected { background: #da542a; color: #ffffff; font-weight: 600; }
QListWidget::item:hover:!selected { background: #262c4a; }
QPlainTextEdit { background: #191d31; border: 1px solid #2e3452; border-radius: 10px; padding: 12px; color: #eef1ff; }
QPushButton { background: #2c3354; border: 0; border-radius: 8px; padding: 8px 14px; font-weight: 600; color: #ffffff; }
QPushButton:hover { background: #3b446e; }
QLabel#title { font-size: 18px; font-weight: 700; }
QLabel#sub { color: #aeb6d6; font-size: 12px; }
"""


def read_text(path, default=''):
    try:
        return Path(path).read_text(errors='replace').strip()
    except OSError:
        return default


def run_cmd(*args):
    try:
        return subprocess.check_output(args, stderr=subprocess.DEVNULL, text=True, timeout=2).strip()
    except (OSError, subprocess.SubprocessError):
        return ''


def collect_sections():
    sections = []

    # 1. System & CPU
    sys_lines = [
        f'Hostname     : {platform.node()}',
        f'Kernel       : {platform.release()} ({platform.version()})',
        f'Architecture : {platform.machine()}',
    ]
    dmi = Path('/sys/class/dmi/id')
    if dmi.exists():
        for field in ('sys_vendor', 'product_name', 'bios_vendor', 'bios_version', 'board_name'):
            val = read_text(dmi / field)
            if val:
                sys_lines.append(f'{field:13s}: {val}')
    cpu_lines = read_text('/proc/cpuinfo').splitlines()
    models = [l.split(':', 1)[1].strip() for l in cpu_lines if l.startswith('model name')]
    if models:
        sys_lines.append(f'CPU Model    : {models[0]}')
        sys_lines.append(f'CPU Cores    : {len(models)}')
    mem = {}
    for l in read_text('/proc/meminfo').splitlines():
        if ':' in l:
            k, v = l.split(':', 1)
            mem[k] = v.strip()
    if 'MemTotal' in mem:
        sys_lines.append(f'Memory Total : {mem["MemTotal"]} (Available: {mem.get("MemAvailable", "?")})')
    sections.append(('System & CPU', '\n'.join(sys_lines)))

    # 2. PCI Devices
    pci_text = run_cmd('lspci', '-nnk') or run_cmd('lspci')
    if not pci_text:
        pci_rows = []
        for dev in sorted(Path('/sys/bus/pci/devices').glob('*')):
            ven = read_text(dev / 'vendor')
            did = read_text(dev / 'device')
            cls = read_text(dev / 'class')
            drv = (dev / 'driver').resolve().name if (dev / 'driver').is_symlink() else 'none'
            pci_rows.append(f'{dev.name}  vendor={ven} device={did} class={cls} driver={drv}')
        pci_text = '\n'.join(pci_rows) or 'No PCI devices visible.'
    sections.append(('PCI Devices', pci_text))

    # 3. USB Devices
    usb_rows = []
    for dev in sorted(Path('/sys/bus/usb/devices').glob('*')):
        if not (dev / 'idVendor').exists():
            continue
        vid = read_text(dev / 'idVendor')
        pid = read_text(dev / 'idProduct')
        mfg = read_text(dev / 'manufacturer')
        prod = read_text(dev / 'product')
        spd = read_text(dev / 'speed')
        usb_rows.append(f'{dev.name:10s} {vid}:{pid}  {mfg} {prod} ({spd} Mbps)'.strip())
    sections.append(('USB Devices', '\n'.join(usb_rows) or 'No USB devices detected.'))

    # 4. Storage & Partitions
    blk_rows = []
    for dev in sorted(Path('/sys/block').glob('*')):
        sectors = read_text(dev / 'size', '0')
        bytes_sz = int(sectors) * 512 if sectors.isdigit() else 0
        mib = bytes_sz / (1024 ** 2)
        model = read_text(dev / 'device/model') or read_text(dev / 'device/name') or 'Virtual/Block'
        rem = 'removable' if read_text(dev / 'removable') == '1' else 'fixed'
        ro = 'RO' if read_text(dev / 'ro') == '1' else 'RW'
        blk_rows.append(f'/dev/{dev.name:10s} {mib:8.1f} MiB  [{rem}, {ro}]  {model}')
    parts = read_text('/proc/partitions')
    storage_text = ('Block Devices:\n' + ('\n'.join(blk_rows) or 'None') +
                    '\n\nKernel Partitions (/proc/partitions):\n' + (parts or 'None'))
    sections.append(('Storage & Drives', storage_text))

    # 5. Network Interfaces
    net_rows = []
    for iface in sorted(Path('/sys/class/net').glob('*')):
        mac = read_text(iface / 'address')
        state = read_text(iface / 'operstate')
        mtu = read_text(iface / 'mtu')
        drv = (iface / 'device/driver').resolve().name if (iface / 'device/driver').is_symlink() else 'virtual/built-in'
        net_rows.append(f'{iface.name:12s} state={state:8s} mac={mac} mtu={mtu} driver={drv}')
    ip_out = run_cmd('ip', '-o', 'addr', 'show')
    dns_out = read_text('/etc/resolv.conf')
    net_text = '\n'.join(net_rows) or 'No network interfaces.'
    if ip_out:
        net_text += '\n\nAddresses (ip -o addr show):\n' + ip_out
    if dns_out:
        net_text += '\n\nDNS (/etc/resolv.conf):\n' + dns_out
    sections.append(('Network Adapters', net_text))

    # 6. Display & Input
    disp_rows = []
    for drm in sorted(Path('/sys/class/drm').glob('card*-*')):
        status = read_text(drm / 'status', 'unknown')
        modes = ', '.join(read_text(drm / 'modes').splitlines()[:6])
        disp_rows.append(f'{drm.name}: status={status} modes=[{modes}]')
    xrandr_out = run_cmd('xrandr', '--query')
    inp_rows = []
    for ev in sorted(Path('/sys/class/input').glob('event*')):
        name = read_text(ev / 'device/name')
        if name:
            inp_rows.append(f'/dev/input/{ev.name}: {name}')
    disp_text = ('DRM Connectors:\n' + ('\n'.join(disp_rows) or 'None') +
                 '\n\nInput Devices:\n' + ('\n'.join(inp_rows) or 'None'))
    if xrandr_out:
        disp_text += '\n\nXorg Display (xrandr):\n' + xrandr_out
    sections.append(('Display & Input', disp_text))

    # 7. Kernel Modules
    mods = read_text('/proc/modules') or 'No loadable kernel modules currently loaded.'
    sections.append(('Kernel Modules', mods))

    return sections


class DeviceManager(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Eran Device Manager')
        self.resize(860, 560)
        icon_path = Path('/usr/share/eran/assets/radio.svg')
        if not icon_path.exists():
            icon_path = Path(__file__).resolve().parents[2] / 'desktop/assets/radio.svg'
        if icon_path.exists():
            self.setWindowIcon(QIcon(str(icon_path)))
        self.setStyleSheet(STYLE)

        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(14, 14, 14, 14)
        root.setSpacing(10)

        top = QHBoxLayout()
        hdr = QVBoxLayout()
        t = QLabel('Eran Device Manager & Diagnostics')
        t.setObjectName('title')
        s = QLabel('Live hardware inventory from Linux /sys, /proc, and system utilities')
        s.setObjectName('sub')
        hdr.addWidget(t)
        hdr.addWidget(s)
        top.addLayout(hdr, 1)
        refresh_btn = QPushButton('Refresh')
        refresh_btn.clicked.connect(self.reload)
        export_btn = QPushButton('Export Report…')
        export_btn.clicked.connect(self.export_report)
        top.addWidget(refresh_btn)
        top.addWidget(export_btn)
        root.addLayout(top)

        body = QHBoxLayout()
        body.setSpacing(12)
        self.nav = QListWidget()
        self.nav.setFixedWidth(210)
        self.nav.currentRowChanged.connect(self.show_section)
        self.view = QPlainTextEdit()
        self.view.setReadOnly(True)
        self.view.setFont(QFont('DejaVu Sans Mono', 10))
        body.addWidget(self.nav)
        body.addWidget(self.view, 1)
        root.addLayout(body, 1)

        self.sections = []
        self.reload()

    def reload(self):
        row = max(0, self.nav.currentRow())
        self.sections = collect_sections()
        self.nav.clear()
        for title, _ in self.sections:
            self.nav.addItem(title)
        self.nav.setCurrentRow(min(row, len(self.sections) - 1))

    def show_section(self, idx):
        if 0 <= idx < len(self.sections):
            self.view.setPlainText(self.sections[idx][1])

    def export_report(self):
        default_dir = Path.home() / 'Documents'
        if not default_dir.exists():
            default_dir = Path.home()
        path, _ = QFileDialog.getSaveFileName(
            self, 'Export Hardware Report', str(default_dir / 'eran-hardware-report.txt'), 'Text Files (*.txt)'
        )
        if not path:
            return
        try:
            report = '\n\n'.join(f'=== {title} ===\n{body}' for title, body in self.sections)
            Path(path).write_text(report + '\n')
            QMessageBox.information(self, 'Export Report', f'Saved report to {path}')
        except OSError as e:
            QMessageBox.warning(self, 'Export Report', str(e))


if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    win = DeviceManager()
    win.show()
    sys.exit(app.exec_())
