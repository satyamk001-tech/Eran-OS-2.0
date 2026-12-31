#!/usr/bin/python3
"""Eran Device Manager — Real Linux hardware & driver diagnostics."""
import subprocess
import sys
from pathlib import Path
from PyQt5.QtCore import Qt
from PyQt5.QtGui import QIcon, QFont
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
    QListWidget, QPlainTextEdit, QPushButton, QLabel, QFileDialog, QMessageBox
)

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import eran_native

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
    """Collect 7 live hardware sections using native C /sys+/proc readers."""
    sections = [
        ('System & CPU', eran_native.collect_device_text('system_cpu')),
        ('PCI Devices', run_cmd('lspci', '-nnk') or run_cmd('lspci') or eran_native.collect_device_text('pci_sysfs')),
        ('USB Devices', eran_native.collect_device_text('usb')),
        ('Storage & Drives', eran_native.collect_device_text('storage')),
    ]

    net_text = eran_native.collect_device_text('net_sys') or 'No network interfaces.'
    ip_out = run_cmd('ip', '-o', 'addr', 'show')
    dns_out = read_text('/etc/resolv.conf')
    if ip_out:
        net_text += '\n\nAddresses (ip -o addr show):\n' + ip_out
    if dns_out:
        net_text += '\n\nDNS (/etc/resolv.conf):\n' + dns_out
    sections.append(('Network Adapters', net_text))

    disp_text = eran_native.collect_device_text('drm_input')
    xrandr_out = run_cmd('xrandr', '--query')
    if xrandr_out:
        disp_text += '\n\nXorg Display (xrandr):\n' + xrandr_out
    sections.append(('Display & Input', disp_text))

    sections.append(('Kernel Modules', eran_native.collect_device_text('modules')))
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
