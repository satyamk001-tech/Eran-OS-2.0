#!/usr/bin/python3
"""Eran Assistant — Local system-aware helper and launcher for Eran OS 2.0."""
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path
from PyQt5.QtCore import Qt
from PyQt5.QtGui import QIcon
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
    QPlainTextEdit, QLineEdit, QPushButton, QLabel
)

STYLE = """
QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; font-size: 13px; }
QLabel#title { font-size: 18px; font-weight: 700; }
QLabel#sub { color: #aeb6d6; font-size: 12px; }
QPlainTextEdit { background: #191d31; border: 1px solid #2e3452; border-radius: 12px; padding: 12px; color: #eef1ff; }
QLineEdit { background: #202641; border: 1px solid #394260; border-radius: 9px; padding: 9px 12px; color: #ffffff; }
QPushButton { background: #2c3354; border: 0; border-radius: 9px; padding: 8px 14px; font-weight: 600; color: #ffffff; }
QPushButton:hover { background: #3b446e; }
QPushButton#primary { background: #da542a; }
QPushButton#primary:hover { background: #eb6338; }
"""


def system_summary():
    mem = {}
    for line in Path('/proc/meminfo').read_text().splitlines():
        if ':' in line:
            k, v = line.split(':', 1)
            mem[k] = int(v.strip().split()[0])
    total = mem.get('MemTotal', 0) / 1024
    avail = mem.get('MemAvailable', mem.get('MemFree', 0)) / 1024
    up = float(Path('/proc/uptime').read_text().split()[0])
    du = shutil.disk_usage('/')
    return (
        f'Host: {platform.node()} | Kernel: {platform.release()} ({platform.machine()})\n'
        f'RAM: {total - avail:.0f} MiB used / {total:.0f} MiB total ({avail:.0f} MiB available)\n'
        f'Root (/): {du.free / 2**20:.0f} MiB free of {du.total / 2**20:.0f} MiB\n'
        f'Uptime: {int(up // 60)} min {int(up % 60)} sec'
    )


def network_summary():
    try:
        ips = subprocess.check_output(['ip', '-o', '-4', 'addr', 'show'], text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.SubprocessError):
        ips = 'ip utility unavailable'
    dns = Path('/etc/resolv.conf').read_text().strip() if Path('/etc/resolv.conf').exists() else 'No /etc/resolv.conf'
    return f'IPv4 interfaces:\n{ips}\n\nDNS config:\n{dns}'


def storage_summary():
    lines = []
    for dev in sorted(Path('/sys/block').glob('*')):
        if dev.name.startswith(('loop', 'ram')):
            continue
        try:
            sz = int((dev / 'size').read_text().strip()) * 512
            lines.append(f'/dev/{dev.name}: {sz / (1024**2):.1f} MiB')
        except OSError:
            continue
    return 'Block devices:\n' + ('\n'.join(lines) if lines else 'None detected')


APP_COMMANDS = {
    'files': ('Eran Files', ['eran-files']),
    'this pc': ('This PC', ['eran-files', '--this-pc']),
    'trash': ('Eran Trash', ['eran-files', '--trash']),
    'task': ('Eran Task Manager', ['eran-task-manager']),
    'process': ('Eran Task Manager', ['eran-task-manager']),
    'device': ('Eran Device Manager', ['eran-device-manager']),
    'hardware': ('Eran Device Manager', ['eran-device-manager']),
    'calc': ('Eran Calculator', ['eran-calculator']),
    'terminal': ('Terminal', ['eran-terminal']),
    'install': ('Install Eran OS', ['eran-install-run']),
}


def answer_query(query: str, launch_fn=None) -> str:
    q = query.strip().casefold()
    if not q:
        return 'Ask about system health, memory, storage, network, shortcuts, or say "open files / task manager / device manager / calculator / terminal".'
    if any(w in q for w in ('open ', 'launch ', 'start ')):
        for key, (label, cmd) in APP_COMMANDS.items():
            if key in q:
                if launch_fn:
                    ok, err = launch_fn(cmd)
                    return f'Launched {label}.' if ok else f'Could not launch {label}: {err}'
                return f'Ready to launch {label} ({" ".join(cmd)}).'
    if any(w in q for w in ('status', 'health', 'cpu', 'ram', 'memory', 'uptime', 'system')):
        return system_summary()
    if any(w in q for w in ('net', 'ip', 'dns', 'wifi', 'internet')):
        return network_summary()
    if any(w in q for w in ('disk', 'drive', 'storage', 'partition')):
        return storage_summary()
    if any(w in q for w in ('shortcut', 'key', 'help')):
        return (
            'Eran OS 2.0 Shortcuts:\n'
            '• Ctrl+K (on desktop) : Command Palette\n'
            '• Ctrl+Shift+F : Focus Timer\n'
            '• Ctrl+Shift+N : Quick Notes\n'
            '• Super+E : Open Eran Files\n'
            '• Ctrl+Alt+T : Open Terminal\n'
            '• Alt+Tab : Switch Windows\n'
            '• Alt+F4 : Close Window\n'
            '• Super+D : Show Desktop'
        )
    return (
        'Local Eran Assistant can inspect live system metrics and launch tools.\n'
        'Try: "system status", "network", "storage", "shortcuts", or "open task manager".'
    )


class EranAssistant(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Eran Assistant')
        self.resize(620, 480)
        icon_p = Path('/usr/share/eran/assets/eran.svg')
        if not icon_p.exists():
            icon_p = Path(__file__).resolve().parents[2] / 'desktop/assets/eran.svg'
        if icon_p.exists():
            self.setWindowIcon(QIcon(str(icon_p)))
        self.setStyleSheet(STYLE)

        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(16, 16, 16, 16)
        root.setSpacing(10)

        t = QLabel('Eran Assistant (Offline System Helper)')
        t.setObjectName('title')
        s = QLabel('Reads real Linux /proc, /sys, and network state; launches Eran OS tools.')
        s.setObjectName('sub')
        root.addWidget(t)
        root.addWidget(s)

        chips = QHBoxLayout()
        for text, cmd in [
            ('System Status', 'system status'),
            ('Network & DNS', 'network'),
            ('Storage', 'storage'),
            ('Shortcuts', 'shortcuts'),
        ]:
            b = QPushButton(text)
            b.clicked.connect(lambda _=False, q=cmd: self.ask(q))
            chips.addWidget(b)
        root.addLayout(chips)

        self.transcript = QPlainTextEdit()
        self.transcript.setReadOnly(True)
        root.addWidget(self.transcript, 1)

        row = QHBoxLayout()
        self.input = QLineEdit()
        self.input.setPlaceholderText('Ask about system health, network, storage, or type "open calculator"…')
        self.input.returnPressed.connect(lambda: self.ask(self.input.text()))
        send = QPushButton('Ask')
        send.setObjectName('primary')
        send.clicked.connect(lambda: self.ask(self.input.text()))
        row.addWidget(self.input, 1)
        row.addWidget(send)
        root.addLayout(row)

        self.transcript.appendPlainText('Eran Assistant ready.\n' + system_summary() + '\n')

    def _launch(self, cmd):
        try:
            subprocess.Popen(cmd, start_new_session=True)
            return True, ''
        except OSError as e:
            return False, str(e)

    def ask(self, text):
        text = text.strip()
        if not text:
            return
        self.input.clear()
        reply = answer_query(text, self._launch)
        self.transcript.appendPlainText(f'You: {text}\nEran: {reply}\n')


if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    win = EranAssistant()
    win.show()
    sys.exit(app.exec_())
