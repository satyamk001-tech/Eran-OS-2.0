#!/usr/bin/python3
"""Eran Task Manager — Real-time Linux process, CPU, memory, and network monitor."""
import os
import pwd
import signal
import sys
import time
import shutil
from pathlib import Path
from PyQt5.QtCore import Qt, QTimer
from PyQt5.QtGui import QIcon, QColor
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout, QLabel,
    QLineEdit, QPushButton, QTableWidget, QTableWidgetItem, QTabWidget,
    QHeaderView, QProgressBar, QMessageBox, QFrame, QAbstractItemView
)

STYLE = """
QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; font-size: 13px; }
QFrame#card { background: #1d2138; border: 1px solid #313757; border-radius: 12px; }
QLabel#title { font-size: 18px; font-weight: 700; }
QLabel#sub { color: #aeb6d6; font-size: 12px; }
QLabel#metric { font-size: 20px; font-weight: 700; color: #ffffff; }
QLineEdit { background: #202641; border: 1px solid #394260; border-radius: 9px; padding: 7px 10px; color: #ffffff; }
QPushButton { background: #2c3354; border: 0; border-radius: 8px; padding: 7px 13px; font-weight: 600; color: #ffffff; }
QPushButton:hover { background: #3b446e; }
QPushButton#danger { background: #b83a4b; }
QPushButton#danger:hover { background: #d6495c; }
QProgressBar { background: #282d4a; border: 0; border-radius: 5px; height: 8px; text-align: center; }
QProgressBar::chunk { background: #da542a; border-radius: 5px; }
QTableWidget { background: #191d31; border: 1px solid #2e3452; border-radius: 10px; gridline-color: #272c47; selection-background-color: #da542a; }
QHeaderView::section { background: #212640; color: #cfd5ef; padding: 6px; border: 0; border-bottom: 1px solid #333a5c; font-weight: 600; }
QTabWidget::pane { border: 0; }
QTabBar::tab { background: #1d2138; color: #b8c0de; min-width: 150px; padding: 8px 14px; border-radius: 8px; margin-right: 6px; font-weight: 600; }
QTabBar::tab:selected { background: #da542a; color: #ffffff; }
"""


def read_cpu_times():
    """Return (total_jiffies, idle_jiffies) from /proc/stat."""
    line = Path('/proc/stat').read_text().splitlines()[0]
    parts = [int(x) for x in line.split()[1:]]
    idle = parts[3] + (parts[4] if len(parts) > 4 else 0)
    return sum(parts), idle


def read_meminfo():
    """Return dictionary of /proc/meminfo values in KiB."""
    data = {}
    for line in Path('/proc/meminfo').read_text().splitlines():
        if ':' not in line:
            continue
        k, v = line.split(':', 1)
        num = v.strip().split()[0]
        if num.isdigit():
            data[k] = int(num)
    return data


def read_net_bytes():
    """Return (rx_bytes, tx_bytes, per_iface_list) from /proc/net/dev."""
    rx_total = tx_total = 0
    ifaces = []
    for line in Path('/proc/net/dev').read_text().splitlines()[2:]:
        if ':' not in line:
            continue
        iface, rest = line.split(':', 1)
        iface = iface.strip()
        cols = rest.split()
        if len(cols) >= 9:
            rx, tx = int(cols[0]), int(cols[8])
            ifaces.append((iface, rx, tx))
            if iface != 'lo':
                rx_total += rx
                tx_total += tx
    return rx_total, tx_total, ifaces


def fmt_bytes(n):
    for unit in ('B', 'KiB', 'MiB', 'GiB', 'TiB'):
        if n < 1024 or unit == 'TiB':
            return f'{n:.1f} {unit}' if unit != 'B' else f'{int(n)} B'
        n /= 1024.0


def fmt_uptime(sec):
    sec = int(sec)
    h, rem = divmod(sec, 3600)
    m, s = divmod(rem, 60)
    return f'{h:02d}:{m:02d}:{s:02d}'


class NumericItem(QTableWidgetItem):
    def __init__(self, text, value):
        super().__init__(text)
        self.value = value

    def __lt__(self, other):
        if isinstance(other, NumericItem):
            return self.value < other.value
        return super().__lt__(other)


class TaskManager(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Eran Task Manager')
        self.resize(880, 580)
        icon_path = Path('/usr/share/eran/assets/monitor.svg')
        if not icon_path.exists():
            icon_path = Path(__file__).resolve().parents[2] / 'desktop/assets/monitor.svg'
        if icon_path.exists():
            self.setWindowIcon(QIcon(str(icon_path)))
        self.setStyleSheet(STYLE)

        self.prev_cpu = read_cpu_times()
        self.prev_proc_cpu = {}
        self.prev_net = (time.monotonic(), *read_net_bytes()[:2])
        self.clk_tck = os.sysconf('SC_CLK_TCK') if hasattr(os, 'sysconf') else 100
        self.page_kb = os.sysconf('SC_PAGESIZE') // 1024 if hasattr(os, 'sysconf') else 4

        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(14, 14, 14, 14)
        root.setSpacing(12)

        # Header summary cards
        cards = QHBoxLayout()
        cards.setSpacing(10)
        self.cpu_val, self.cpu_bar, c_card = self._card('CPU Usage', '0.0%')
        self.mem_val, self.mem_bar, m_card = self._card('Memory', '0 MiB')
        self.net_val, _, n_card = self._card('Network I/O', '0 B/s', progress=False)
        self.sys_val, _, s_card = self._card('System', 'Uptime 00:00:00', progress=False)
        for c in (c_card, m_card, n_card, s_card):
            cards.addWidget(c, 1)
        root.addLayout(cards)

        self.tabs = QTabWidget()
        root.addWidget(self.tabs, 1)

        # Processes tab
        proc_tab = QWidget()
        pl = QVBoxLayout(proc_tab)
        pl.setContentsMargins(0, 8, 0, 0)
        bar = QHBoxLayout()
        self.search = QLineEdit()
        self.search.setPlaceholderText('Filter processes by name, PID, or user…')
        self.search.textChanged.connect(self.apply_filter)
        bar.addWidget(self.search, 1)
        self.proc_count = QLabel('0 processes')
        self.proc_count.setObjectName('sub')
        bar.addWidget(self.proc_count)
        end_btn = QPushButton('End Process')
        end_btn.clicked.connect(lambda: self.signal_selected(signal.SIGTERM, 'Terminate'))
        kill_btn = QPushButton('Force Kill')
        kill_btn.setObjectName('danger')
        kill_btn.clicked.connect(lambda: self.signal_selected(signal.SIGKILL, 'Force kill'))
        bar.addWidget(end_btn)
        bar.addWidget(kill_btn)
        pl.addLayout(bar)

        self.table = QTableWidget(0, 6)
        self.table.setHorizontalHeaderLabels(['PID', 'Name', 'User', 'State', 'CPU %', 'Memory'])
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.table.setSelectionMode(QAbstractItemView.SingleSelection)
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.table.setSortingEnabled(True)
        self.table.verticalHeader().setVisible(False)
        hdr = self.table.horizontalHeader()
        hdr.setSectionResizeMode(1, QHeaderView.Stretch)
        for col in (0, 2, 3, 4, 5):
            hdr.setSectionResizeMode(col, QHeaderView.ResizeToContents)
        pl.addWidget(self.table, 1)
        self.tabs.addTab(proc_tab, 'Processes')

        # Resources tab
        res_tab = QWidget()
        rl = QVBoxLayout(res_tab)
        rl.setContentsMargins(0, 8, 0, 0)
        self.res_table = QTableWidget(0, 3)
        self.res_table.setHorizontalHeaderLabels(['Resource', 'Current Value', 'Details'])
        self.res_table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.res_table.verticalHeader().setVisible(False)
        self.res_table.horizontalHeader().setSectionResizeMode(0, QHeaderView.ResizeToContents)
        self.res_table.horizontalHeader().setSectionResizeMode(1, QHeaderView.ResizeToContents)
        self.res_table.horizontalHeader().setSectionResizeMode(2, QHeaderView.Stretch)
        rl.addWidget(self.res_table, 1)
        self.tabs.addTab(res_tab, 'Resources && Storage')

        self.timer = QTimer(self)
        self.timer.timeout.connect(self.refresh)
        self.timer.start(1500)
        self.refresh()

    def _card(self, title, initial, progress=True):
        f = QFrame()
        f.setObjectName('card')
        lay = QVBoxLayout(f)
        lay.setContentsMargins(12, 10, 12, 10)
        lay.setSpacing(5)
        t = QLabel(title)
        t.setObjectName('sub')
        v = QLabel(initial)
        v.setObjectName('metric')
        lay.addWidget(t)
        lay.addWidget(v)
        bar = None
        if progress:
            bar = QProgressBar()
            bar.setRange(0, 100)
            bar.setTextVisible(False)
            lay.addWidget(bar)
        return v, bar, f

    def _uid_name(self, uid):
        try:
            return pwd.getpwuid(uid).pw_name
        except KeyError:
            return str(uid)

    def refresh(self):
        # CPU
        cur_cpu = read_cpu_times()
        d_total = max(1, cur_cpu[0] - self.prev_cpu[0])
        d_idle = max(0, cur_cpu[1] - self.prev_cpu[1])
        cpu_pct = max(0.0, min(100.0, 100.0 * (d_total - d_idle) / d_total))
        self.prev_cpu = cur_cpu
        self.cpu_val.setText(f'{cpu_pct:.1f}%')
        self.cpu_bar.setValue(round(cpu_pct))

        # Memory
        mem = read_meminfo()
        total_kib = mem.get('MemTotal', 1)
        avail_kib = mem.get('MemAvailable', mem.get('MemFree', 0))
        used_kib = max(0, total_kib - avail_kib)
        mem_pct = 100.0 * used_kib / max(1, total_kib)
        self.mem_val.setText(f'{used_kib / 1024:.0f} / {total_kib / 1024:.0f} MiB')
        self.mem_bar.setValue(round(mem_pct))

        # Network
        now = time.monotonic()
        rx, tx, ifaces = read_net_bytes()
        dt = max(0.1, now - self.prev_net[0])
        rx_rate = max(0.0, (rx - self.prev_net[1]) / dt)
        tx_rate = max(0.0, (tx - self.prev_net[2]) / dt)
        self.prev_net = (now, rx, tx)
        self.net_val.setText(f'↓ {fmt_bytes(rx_rate)}/s  ↑ {fmt_bytes(tx_rate)}/s')

        # Uptime & load
        up_sec = float(Path('/proc/uptime').read_text().split()[0])
        load1 = Path('/proc/loadavg').read_text().split()[0]
        self.sys_val.setText(f'Up {fmt_uptime(up_sec)} · Load {load1}')

        # Processes
        selected_pid = self._selected_pid()
        procs = []
        new_proc_cpu = {}
        ncpu = max(1, os.cpu_count() or 1)
        for entry in Path('/proc').iterdir():
            if not entry.name.isdigit():
                continue
            pid = int(entry.name)
            try:
                stat_txt = (entry / 'stat').read_text()
                rparen = stat_txt.rfind(')')
                name = stat_txt[stat_txt.find('(') + 1:rparen]
                fields = stat_txt[rparen + 2:].split()
                state = fields[0]
                proc_jiffies = int(fields[11]) + int(fields[12])
                rss_pages = int(fields[21])
                uid = entry.stat().st_uid
                cmd = (entry / 'cmdline').read_bytes().replace(b'\x00', b' ').decode('utf-8', 'replace').strip()
            except (OSError, ValueError, IndexError):
                continue
            new_proc_cpu[pid] = proc_jiffies
            prev_j = self.prev_proc_cpu.get(pid)
            p_cpu = 0.0 if prev_j is None else max(0.0, 100.0 * ncpu * (proc_jiffies - prev_j) / d_total)
            rss_kib = rss_pages * self.page_kb
            procs.append((pid, cmd or name, self._uid_name(uid), state, p_cpu, rss_kib))
        self.prev_proc_cpu = new_proc_cpu

        sorting = self.table.isSortingEnabled()
        self.table.setSortingEnabled(False)
        self.table.setRowCount(len(procs))
        for row, (pid, name, user, state, p_cpu, rss_kib) in enumerate(procs):
            self.table.setItem(row, 0, NumericItem(str(pid), pid))
            self.table.setItem(row, 1, QTableWidgetItem(name))
            self.table.setItem(row, 2, QTableWidgetItem(user))
            self.table.setItem(row, 3, QTableWidgetItem(state))
            self.table.setItem(row, 4, NumericItem(f'{p_cpu:.1f}%', p_cpu))
            self.table.setItem(row, 5, NumericItem(f'{rss_kib / 1024:.1f} MiB', rss_kib))
            if pid == selected_pid:
                self.table.selectRow(row)
        self.table.setSortingEnabled(sorting)
        self.proc_count.setText(f'{len(procs)} processes')
        self.apply_filter()

        # Resources tab
        rows = [
            ('CPU Cores', str(ncpu), self._cpu_model()),
            ('RAM Total / Available', f'{total_kib / 1024:.0f} MiB / {avail_kib / 1024:.0f} MiB',
             f'Buffers {mem.get("Buffers", 0) // 1024} MiB · Cached {mem.get("Cached", 0) // 1024} MiB'),
            ('Swap', f'{(mem.get("SwapTotal", 0) - mem.get("SwapFree", 0)) // 1024} / {mem.get("SwapTotal", 0) // 1024} MiB',
             'Swap space usage'),
        ]
        for iface, rxb, txb in ifaces:
            rows.append((f'Net: {iface}', f'RX {fmt_bytes(rxb)}', f'TX {fmt_bytes(txb)}'))
        seen_mounts = set()
        for line in Path('/proc/mounts').read_text().splitlines():
            parts = line.split()
            if len(parts) < 3 or parts[1] in seen_mounts:
                continue
            dev, mnt, fstype = parts[0], parts[1], parts[2]
            if fstype in ('proc', 'sysfs', 'devpts', 'cgroup', 'cgroup2', 'pstore', 'securityfs', 'efivarfs', 'debugfs', 'tracefs', 'configfs', 'fusectl'):
                continue
            seen_mounts.add(mnt)
            try:
                du = shutil.disk_usage(mnt)
                rows.append((f'Mount: {mnt}', f'{du.used / 2**20:.0f} / {du.total / 2**20:.0f} MiB', f'{dev} ({fstype})'))
            except OSError:
                continue
        self.res_table.setRowCount(len(rows))
        for i, (k, v, d) in enumerate(rows):
            self.res_table.setItem(i, 0, QTableWidgetItem(k))
            self.res_table.setItem(i, 1, QTableWidgetItem(v))
            self.res_table.setItem(i, 2, QTableWidgetItem(d))

    def _cpu_model(self):
        try:
            for line in Path('/proc/cpuinfo').read_text().splitlines():
                if line.startswith('model name'):
                    return line.split(':', 1)[1].strip()
        except OSError:
            pass
        return 'x86_64 processor'

    def _selected_pid(self):
        rows = self.table.selectionModel().selectedRows()
        if not rows:
            return None
        item = self.table.item(rows[0].row(), 0)
        return int(item.text()) if item else None

    def apply_filter(self):
        q = self.search.text().strip().casefold()
        for row in range(self.table.rowCount()):
            if not q:
                self.table.setRowHidden(row, False)
                continue
            match = any(
                q in (self.table.item(row, col).text().casefold() if self.table.item(row, col) else '')
                for col in (0, 1, 2)
            )
            self.table.setRowHidden(row, not match)

    def signal_selected(self, sig, verb):
        pid = self._selected_pid()
        if pid is None:
            QMessageBox.information(self, 'Eran Task Manager', 'Select a process first.')
            return
        if pid <= 1:
            QMessageBox.warning(self, 'Eran Task Manager', 'Refusing to signal init (PID 1).')
            return
        name = self.table.item(self.table.currentRow(), 1).text()
        if QMessageBox.question(self, verb, f'{verb} process {name} (PID {pid})?',
                                QMessageBox.Yes | QMessageBox.No, QMessageBox.No) != QMessageBox.Yes:
            return
        try:
            os.kill(pid, sig)
            self.refresh()
        except OSError as e:
            QMessageBox.warning(self, verb, str(e))


if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    win = TaskManager()
    win.show()
    sys.exit(app.exec_())
