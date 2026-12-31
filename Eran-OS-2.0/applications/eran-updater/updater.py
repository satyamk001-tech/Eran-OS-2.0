#!/usr/bin/python3
"""Eran Updater & Recovery — System manifest, connectivity check, and recovery tools."""
import datetime
import os
import platform
import shutil
import ssl
import subprocess
import sys
import urllib.request
from pathlib import Path
from PyQt5.QtCore import Qt, QThread, pyqtSignal
from PyQt5.QtGui import QIcon, QFont
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout, QLabel,
    QLineEdit, QPushButton, QTableWidget, QTableWidgetItem, QTabWidget,
    QHeaderView, QPlainTextEdit, QMessageBox, QFrame
)

STYLE = """
QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; font-size: 13px; }
QFrame#card { background: #1c2036; border: 1px solid #2e3452; border-radius: 12px; }
QLabel#title { font-size: 18px; font-weight: 700; }
QLabel#sub { color: #aeb6d6; font-size: 12px; }
QLineEdit { background: #202641; border: 1px solid #394260; border-radius: 8px; padding: 7px 10px; color: #ffffff; }
QPushButton { background: #2c3354; border: 0; border-radius: 8px; padding: 8px 14px; font-weight: 600; color: #ffffff; }
QPushButton:hover { background: #3b446e; }
QPushButton#primary { background: #da542a; }
QPushButton#primary:hover { background: #eb6338; }
QTableWidget { background: #191d31; border: 1px solid #2e3452; border-radius: 10px; gridline-color: #272c47; selection-background-color: #da542a; }
QHeaderView::section { background: #212640; color: #cfd5ef; padding: 6px; border: 0; border-bottom: 1px solid #333a5c; font-weight: 600; }
QPlainTextEdit { background: #191d31; border: 1px solid #2e3452; border-radius: 10px; padding: 10px; color: #dce3ff; }
QTabWidget::pane { border: 0; }
QTabBar::tab { background: #1d2138; color: #b8c0de; min-width: 150px; padding: 8px 14px; border-radius: 8px; margin-right: 6px; font-weight: 600; }
QTabBar::tab:selected { background: #da542a; color: #ffffff; }
"""


def read_packages():
    """Return list of (package, version) from /etc/eran-packages.txt or dpkg-query."""
    for path in (Path('/etc/eran-packages.txt'), Path(__file__).resolve().parents[2] / 'dist/Eran-OS-2.0-packages.txt'):
        if path.exists():
            rows = []
            for line in path.read_text(errors='replace').splitlines():
                parts = line.split(None, 1)
                if len(parts) == 2:
                    rows.append((parts[0], parts[1]))
            if rows:
                return rows
    try:
        out = subprocess.check_output(['dpkg-query', '-W'], text=True, timeout=3, stderr=subprocess.DEVNULL)
        return [tuple(l.split(None, 1)) for l in out.splitlines() if '\t' in l or ' ' in l]
    except (OSError, subprocess.SubprocessError):
        return []


def check_upstream_mirror(url='https://archive.ubuntu.com/ubuntu/'):
    """Perform a real HTTPS HEAD/GET check against the upstream repository."""
    ca = Path('/etc/ssl/certs/ca-certificates.crt')
    ctx = ssl.create_default_context(cafile=str(ca)) if ca.exists() else ssl.create_default_context()
    req = urllib.request.Request(url, method='HEAD', headers={'User-Agent': 'Eran-Updater/2.0'})
    with urllib.request.urlopen(req, timeout=6, context=ctx) as resp:
        return resp.status, resp.getheader('Last-Modified') or 'Reachable'


def repair_user_environment():
    """Ensure standard user directories and fontconfig cache exist."""
    home = Path.home()
    created = []
    for rel in ('Desktop', 'Documents', 'Downloads', '.cache/fontconfig', '.config/Eran', '.local/share/Trash/files', '.local/share/Trash/info'):
        p = home / rel
        if not p.exists():
            p.mkdir(parents=True, exist_ok=True)
            created.append(str(p))
    return created


def export_support_bundle(dest: Path):
    """Collect real system logs and status into a single diagnostic bundle."""
    sections = [
        ('Timestamp', datetime.datetime.now().isoformat()),
        ('OS Release', Path('/etc/os-release').read_text(errors='replace') if Path('/etc/os-release').exists() else platform.platform()),
        ('Kernel', f'{platform.release()} {platform.version()}'),
        ('Mounts', Path('/proc/mounts').read_text(errors='replace') if Path('/proc/mounts').exists() else ''),
        ('Memory', Path('/proc/meminfo').read_text(errors='replace') if Path('/proc/meminfo').exists() else ''),
        ('DNS', Path('/etc/resolv.conf').read_text(errors='replace') if Path('/etc/resolv.conf').exists() else ''),
        ('Xorg Log', Path('/var/log/Xorg.0.log').read_text(errors='replace')[-6000:] if Path('/var/log/Xorg.0.log').exists() else 'Not present'),
    ]
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text('\n\n'.join(f'=== {k} ===\n{v.strip()}' for k, v in sections) + '\n')
    return dest


class MirrorWorker(QThread):
    done = pyqtSignal(bool, str)

    def run(self):
        try:
            code, info = check_upstream_mirror()
            self.done.emit(True, f'Upstream Ubuntu mirror reachable (HTTP {code}, {info}).')
        except Exception as e:
            self.done.emit(False, f'Repository check failed: {e}')


class UpdaterWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Eran Updater & Recovery')
        self.resize(820, 540)
        icon_p = Path('/usr/share/eran/assets/store.svg')
        if not icon_p.exists():
            icon_p = Path(__file__).resolve().parents[2] / 'desktop/assets/store.svg'
        if icon_p.exists():
            self.setWindowIcon(QIcon(str(icon_p)))
        self.setStyleSheet(STYLE)

        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(16, 16, 16, 16)
        root.setSpacing(12)

        t = QLabel('Eran OS 2.0 · System Updates & Recovery')
        t.setObjectName('title')
        mode = 'Installed Disk' if os.environ.get('ERAN_INSTALLED') == '1' else 'Live / Local Session'
        du = shutil.disk_usage('/')
        s = QLabel(f'{mode}  ·  Kernel {platform.release()}  ·  Root free: {du.free / 2**20:.0f} MiB')
        s.setObjectName('sub')
        root.addWidget(t)
        root.addWidget(s)

        tabs = QTabWidget()
        root.addWidget(tabs, 1)

        # Tab 1: Updates & Packages
        upd_tab = QWidget()
        ul = QVBoxLayout(upd_tab)
        ul.setContentsMargins(0, 8, 0, 0)
        top_row = QHBoxLayout()
        self.mirror_lbl = QLabel('Click "Check Upstream Mirror" to verify HTTPS repository connectivity.')
        self.mirror_lbl.setObjectName('sub')
        top_row.addWidget(self.mirror_lbl, 1)
        self.check_btn = QPushButton('Check Upstream Mirror')
        self.check_btn.setObjectName('primary')
        self.check_btn.clicked.connect(self.check_mirror)
        top_row.addWidget(self.check_btn)
        ul.addLayout(top_row)

        self.pkg_filter = QLineEdit()
        self.pkg_filter.setPlaceholderText('Filter staged/installed packages…')
        self.pkg_filter.textChanged.connect(self.filter_packages)
        ul.addWidget(self.pkg_filter)

        self.pkg_table = QTableWidget(0, 2)
        self.pkg_table.setHorizontalHeaderLabels(['Package', 'Version'])
        self.pkg_table.verticalHeader().setVisible(False)
        self.pkg_table.horizontalHeader().setSectionResizeMode(0, QHeaderView.Stretch)
        self.pkg_table.horizontalHeader().setSectionResizeMode(1, QHeaderView.ResizeToContents)
        ul.addWidget(self.pkg_table, 1)
        tabs.addTab(upd_tab, 'Packages')

        # Tab 2: Recovery & Repair
        rec_tab = QWidget()
        rl = QVBoxLayout(rec_tab)
        rl.setContentsMargins(0, 8, 0, 0)
        btns = QHBoxLayout()
        b1 = QPushButton('Repair User Folders')
        b1.clicked.connect(self.do_repair)
        b2 = QPushButton('Reset Desktop Config')
        b2.clicked.connect(self.do_reset_config)
        b3 = QPushButton('Export Support Bundle')
        b3.setObjectName('primary')
        b3.clicked.connect(self.do_export)
        for b in (b1, b2, b3):
            btns.addWidget(b)
        btns.addStretch()
        rl.addLayout(btns)

        self.rec_log = QPlainTextEdit()
        self.rec_log.setReadOnly(True)
        self.rec_log.setFont(QFont('DejaVu Sans Mono', 10))
        rl.addWidget(self.rec_log, 1)
        tabs.addTab(rec_tab, 'Recovery')

        self.load_packages()

    def load_packages(self):
        pkgs = read_packages()
        self.pkg_table.setRowCount(len(pkgs))
        for r, (name, ver) in enumerate(pkgs):
            self.pkg_table.setItem(r, 0, QTableWidgetItem(name))
            self.pkg_table.setItem(r, 1, QTableWidgetItem(ver))

    def filter_packages(self, text):
        q = text.strip().casefold()
        for r in range(self.pkg_table.rowCount()):
            name = self.pkg_table.item(r, 0).text().casefold()
            self.pkg_table.setRowHidden(r, bool(q) and q not in name)

    def check_mirror(self):
        self.check_btn.setEnabled(False)
        self.mirror_lbl.setText('Checking HTTPS connectivity to archive.ubuntu.com…')
        self.worker = MirrorWorker()
        self.worker.done.connect(self._mirror_done)
        self.worker.start()

    def _mirror_done(self, ok, msg):
        self.check_btn.setEnabled(True)
        self.mirror_lbl.setText(msg)

    def do_repair(self):
        created = repair_user_environment()
        self.rec_log.appendPlainText(
            'Created missing directories: ' + ', '.join(created) if created else 'All standard user directories are intact.'
        )

    def do_reset_config(self):
        cfg = Path.home() / '.config/Eran/Desktop.conf'
        if not cfg.exists():
            self.rec_log.appendPlainText('No saved Desktop.conf found (already using defaults).')
            return
        if QMessageBox.question(self, 'Reset Desktop Config', 'Back up and reset Eran Desktop preferences?',
                                QMessageBox.Yes | QMessageBox.No, QMessageBox.No) != QMessageBox.Yes:
            return
        bak = cfg.with_suffix('.conf.bak')
        shutil.copy2(cfg, bak)
        cfg.unlink()
        self.rec_log.appendPlainText(f'Backed up config to {bak} and reset Desktop.conf.')

    def do_export(self):
        dest = Path.home() / 'Documents/eran-support-bundle.txt'
        try:
            export_support_bundle(dest)
            self.rec_log.appendPlainText(f'Exported support bundle to {dest}')
        except OSError as e:
            self.rec_log.appendPlainText(f'Export failed: {e}')


if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    win = UpdaterWindow()
    win.show()
    sys.exit(app.exec_())
