#!/usr/bin/python3
"""Eran Files — File manager, This PC hardware/storage view, Eran Trash, and text editor."""
import datetime
import os
import platform
import shutil
import sys
import urllib.parse
from pathlib import Path
from PyQt5.QtCore import Qt, QDir
from PyQt5.QtGui import QIcon, QFont
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout, QSplitter,
    QListWidget, QListWidgetItem, QTreeView, QFileSystemModel, QLineEdit,
    QInputDialog, QMessageBox, QPlainTextEdit, QFileDialog, QLabel, QPushButton,
    QStackedWidget, QTableWidget, QTableWidgetItem, QHeaderView, QProgressBar,
    QFrame, QMenu, QAction, QAbstractItemView
)

STYLE = """
QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; font-size: 13px; }
QToolBar { background: #1b1f34; border: 0; border-bottom: 1px solid #2d3352; spacing: 6px; padding: 6px; }
QToolButton, QPushButton { background: #292f4d; color: #ffffff; border: 0; border-radius: 7px; padding: 6px 11px; font-weight: 500; }
QToolButton:hover, QPushButton:hover { background: #384066; }
QPushButton#primary { background: #da542a; font-weight: 600; }
QPushButton#primary:hover { background: #eb6338; }
QPushButton#danger { background: #9c3344; }
QPushButton#danger:hover { background: #ba3f53; }
QLineEdit { background: #202641; border: 1px solid #394260; border-radius: 8px; padding: 6px 10px; color: #ffffff; }
QListWidget#sidebar { background: #191d31; border: 0; border-right: 1px solid #2b304d; padding: 8px; outline: none; }
QListWidget#sidebar::item { padding: 9px 11px; border-radius: 8px; margin-bottom: 2px; }
QListWidget#sidebar::item:selected { background: #da542a; color: #ffffff; font-weight: 600; }
QListWidget#sidebar::item:hover:!selected { background: #262c4a; }
QTreeView, QTableWidget { background: #141728; border: 0; gridline-color: #262b45; selection-background-color: #da542a; alternate-background-color: #181c30; }
QHeaderView::section { background: #1d2138; color: #cfd5ef; padding: 6px; border: 0; border-bottom: 1px solid #2e3452; font-weight: 600; }
QFrame#card { background: #1c2036; border: 1px solid #2e3452; border-radius: 12px; }
QLabel#title { font-size: 18px; font-weight: 700; }
QLabel#sub { color: #aeb6d6; font-size: 12px; }
QProgressBar { background: #282d4a; border: 0; border-radius: 4px; height: 8px; }
QProgressBar::chunk { background: #da542a; border-radius: 4px; }
QStatusBar { background: #191d31; color: #b8c0de; border-top: 1px solid #2b304d; }
QMenu { background: #20253d; border: 1px solid #3c4366; padding: 4px; }
QMenu::item { padding: 6px 18px; border-radius: 5px; }
QMenu::item:selected { background: #da542a; }
QPlainTextEdit { background: #141728; color: #eef1ff; border: 0; padding: 10px; }
"""


def trash_dirs():
    base = Path.home() / '.local/share/Trash'
    files_dir = base / 'files'
    info_dir = base / 'info'
    files_dir.mkdir(parents=True, exist_ok=True)
    info_dir.mkdir(parents=True, exist_ok=True)
    return files_dir, info_dir


def fmt_size(num):
    for unit in ('B', 'KiB', 'MiB', 'GiB', 'TiB'):
        if num < 1024 or unit == 'TiB':
            return f'{num:.1f} {unit}' if unit != 'B' else f'{int(num)} B'
        num /= 1024.0


def move_to_trash(src: Path):
    """Move a file or directory into freedesktop Trash with .trashinfo metadata."""
    files_dir, info_dir = trash_dirs()
    src = src.absolute()
    target_name = src.name
    counter = 1
    while (files_dir / target_name).exists() or (info_dir / f'{target_name}.trashinfo').exists():
        target_name = f'{src.stem}_{counter}{src.suffix}'
        counter += 1
    info_file = info_dir / f'{target_name}.trashinfo'
    ts = datetime.datetime.now().strftime('%Y-%m-%dT%H:%M:%S')
    encoded = urllib.parse.quote(str(src), safe='/')
    info_file.write_text(f'[Trash Info]\nPath={encoded}\nDeletionDate={ts}\n')
    shutil.move(str(src), str(files_dir / target_name))


def list_trash():
    files_dir, info_dir = trash_dirs()
    items = []
    for entry in sorted(files_dir.iterdir(), key=lambda p: p.name.casefold()):
        info = info_dir / f'{entry.name}.trashinfo'
        orig_path = str(Path.home() / entry.name)
        deleted_at = ''
        if info.exists():
            for line in info.read_text(errors='replace').splitlines():
                if line.startswith('Path='):
                    orig_path = urllib.parse.unquote(line[5:])
                elif line.startswith('DeletionDate='):
                    deleted_at = line[13:]
        try:
            size = entry.stat().st_size if entry.is_file() else sum(
                f.stat().st_size for f in entry.rglob('*') if f.is_file()
            )
        except OSError:
            size = 0
        items.append((entry, info, orig_path, deleted_at, size))
    return items


def read_mounts():
    mounts = []
    seen = set()
    virtual_fs = {'proc', 'sysfs', 'devtmpfs', 'devpts', 'cgroup', 'cgroup2', 'pstore',
                  'securityfs', 'efivarfs', 'debugfs', 'tracefs', 'configfs', 'fusectl'}
    try:
        lines = Path('/proc/mounts').read_text().splitlines()
    except OSError:
        return mounts
    for line in lines:
        parts = line.split()
        if len(parts) < 3:
            continue
        dev, mnt, fstype = parts[0], parts[1], parts[2]
        if fstype in virtual_fs or mnt in seen:
            continue
        if mnt == '/dev' or mnt.startswith(('/proc', '/sys', '/dev/', '/run')):
            continue
        seen.add(mnt)
        try:
            du = shutil.disk_usage(mnt)
            mounts.append((dev, mnt, fstype, du.total, du.used, du.free))
        except OSError:
            continue
    return mounts


def read_block_devices():
    blocks = []
    sys_blk = Path('/sys/block')
    if not sys_blk.exists():
        return blocks
    for dev in sorted(sys_blk.iterdir()):
        if dev.name.startswith('loop') or dev.name.startswith('ram'):
            continue
        try:
            sectors = int((dev / 'size').read_text().strip())
        except OSError:
            sectors = 0
        if sectors == 0:
            continue
        model = ''
        for cand in (dev / 'device/model', dev / 'device/name'):
            if cand.exists():
                model = cand.read_text(errors='replace').strip()
                break
        rem = (dev / 'removable').read_text().strip() == '1' if (dev / 'removable').exists() else False
        blocks.append((f'/dev/{dev.name}', sectors * 512, model or 'Disk / Block Device', rem))
    return blocks


class Files(QMainWindow):
    def __init__(self, initial=None):
        super().__init__()
        self.resize(960, 580)
        self.setWindowTitle('Eran Files')
        icon_path = Path(__file__).resolve().with_name('assets') / 'files.svg'
        if icon_path.exists():
            self.setWindowIcon(QIcon(str(icon_path)))
        self.setStyleSheet(STYLE)

        self.path = Path.home()
        self.history = []
        self.clipboard = None  # ('copy' | 'cut', Path)
        self.show_hidden = False
        self.children_windows = []

        # Toolbar
        bar = self.addToolBar('Navigate')
        bar.setMovable(False)
        for text, fn in [
            ('Back', self.go_back),
            ('Up', lambda: self.open(self.path.parent)),
            ('Home', lambda: self.open(Path.home())),
            ('This PC', self.show_this_pc),
            ('Trash', self.show_trash),
            ('New folder', self.folder),
            ('New text', lambda: self.edit(None)),
        ]:
            bar.addAction(text, fn)
        self.hidden_act = bar.addAction('Hidden', self.toggle_hidden)
        self.hidden_act.setCheckable(True)
        self.address = QLineEdit()
        self.address.returnPressed.connect(self.navigate_address)
        bar.addWidget(self.address)

        # Main splitter: Sidebar + Stacked views
        splitter = QSplitter(Qt.Horizontal)
        self.setCentralWidget(splitter)

        self.sidebar = QListWidget()
        self.sidebar.setObjectName('sidebar')
        self.sidebar.setFixedWidth(190)
        self.sidebar.itemClicked.connect(self.on_sidebar_click)
        splitter.addWidget(self.sidebar)

        self.stack = QStackedWidget()
        splitter.addWidget(self.stack)
        splitter.setStretchFactor(1, 1)

        # Page 0: Directory browser
        self.model = QFileSystemModel(self)
        self.model.setFilter(QDir.AllEntries | QDir.NoDotAndDotDot)
        self.view = QTreeView()
        self.view.setModel(self.model)
        self.view.setSortingEnabled(True)
        self.view.setAlternatingRowColors(True)
        self.view.setSelectionMode(QAbstractItemView.SingleSelection)
        self.view.setContextMenuPolicy(Qt.CustomContextMenu)
        self.view.customContextMenuRequested.connect(self.context_menu)
        self.view.setColumnWidth(0, 320)
        self.view.doubleClicked.connect(lambda idx: self.open(Path(self.model.filePath(idx))))
        self.stack.addWidget(self.view)

        # Page 1: This PC
        self.pc_page = QWidget()
        self.pc_layout = QVBoxLayout(self.pc_page)
        self.pc_layout.setContentsMargins(18, 18, 18, 18)
        self.pc_layout.setSpacing(12)
        self.stack.addWidget(self.pc_page)

        # Page 2: Eran Trash
        self.trash_page = QWidget()
        tl = QVBoxLayout(self.trash_page)
        tl.setContentsMargins(16, 16, 16, 16)
        tl.setSpacing(10)
        thdr = QHBoxLayout()
        t_lbl = QLabel('Eran Trash (Recycle Bin)')
        t_lbl.setObjectName('title')
        thdr.addWidget(t_lbl, 1)
        restore_btn = QPushButton('Restore Selected')
        restore_btn.setObjectName('primary')
        restore_btn.clicked.connect(self.restore_selected_trash)
        del_btn = QPushButton('Delete Permanently')
        del_btn.clicked.connect(self.purge_selected_trash)
        empty_btn = QPushButton('Empty Trash')
        empty_btn.setObjectName('danger')
        empty_btn.clicked.connect(self.empty_trash)
        for b in (restore_btn, del_btn, empty_btn):
            thdr.addWidget(b)
        tl.addLayout(thdr)
        self.trash_table = QTableWidget(0, 4)
        self.trash_table.setHorizontalHeaderLabels(['Name', 'Original Path', 'Deleted', 'Size'])
        self.trash_table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.trash_table.setSelectionMode(QAbstractItemView.SingleSelection)
        self.trash_table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.trash_table.verticalHeader().setVisible(False)
        self.trash_table.horizontalHeader().setSectionResizeMode(1, QHeaderView.Stretch)
        tl.addWidget(self.trash_table, 1)
        self.stack.addWidget(self.trash_page)

        self.populate_sidebar()
        if initial == '--this-pc':
            self.show_this_pc()
        elif initial == '--trash':
            self.show_trash()
        elif initial and Path(initial).exists():
            self.open(Path(initial))
        else:
            self.open(Path.home())

    def populate_sidebar(self):
        self.sidebar.clear()
        entries = [
            ('This PC', 'this-pc'),
            ('Home', str(Path.home())),
            ('Desktop', str(Path.home() / 'Desktop')),
            ('Documents', str(Path.home() / 'Documents')),
            ('Downloads', str(Path.home() / 'Downloads')),
            ('Eran Trash', 'trash'),
        ]
        for dev, mnt, fstype, total, used, free in read_mounts():
            if mnt not in ('/', str(Path.home())) and not mnt.startswith('/proc'):
                entries.append((f'Drive: {Path(mnt).name or mnt}', mnt))
        for label, target in entries:
            item = QListWidgetItem(label)
            item.setData(Qt.UserRole, target)
            self.sidebar.addItem(item)

    def on_sidebar_click(self, item):
        target = item.data(Qt.UserRole)
        if target == 'this-pc':
            self.show_this_pc()
        elif target == 'trash':
            self.show_trash()
        else:
            p = Path(target)
            if not p.exists():
                p.mkdir(parents=True, exist_ok=True)
            self.open(p)

    def navigate_address(self):
        raw = self.address.text().strip()
        if raw.lower() in ('this pc', 'eran://this-pc'):
            self.show_this_pc()
        elif raw.lower() in ('trash', 'eran://trash'):
            self.show_trash()
        else:
            self.open(Path(raw).expanduser())

    def go_back(self):
        if self.history:
            prev = self.history.pop()
            self.open(prev, record=False)

    def toggle_hidden(self, checked):
        self.show_hidden = checked
        flt = QDir.AllEntries | QDir.NoDotAndDotDot | (QDir.Hidden if checked else QDir.Filters(0))
        self.model.setFilter(flt)

    def show_this_pc(self):
        self.stack.setCurrentWidget(self.pc_page)
        self.address.setText('eran://this-pc')
        while self.pc_layout.count():
            child = self.pc_layout.takeAt(0)
            if child.widget():
                child.widget().deleteLater()

        hdr = QLabel('This PC — System & Storage Drives')
        hdr.setObjectName('title')
        self.pc_layout.addWidget(hdr)

        # System summary card
        sys_card = QFrame()
        sys_card.setObjectName('card')
        sl = QVBoxLayout(sys_card)
        sl.setContentsMargins(14, 12, 14, 12)
        os_name = 'Eran OS 2.0 (Afterglow)'
        if Path('/etc/os-release').exists():
            for line in Path('/etc/os-release').read_text().splitlines():
                if line.startswith('PRETTY_NAME='):
                    os_name = line.split('=', 1)[1].strip().strip('"')
        mem_total = 'Unknown'
        if Path('/proc/meminfo').exists():
            for line in Path('/proc/meminfo').read_text().splitlines():
                if line.startswith('MemTotal:'):
                    kib = int(line.split()[1])
                    mem_total = fmt_size(kib * 1024)
                    break
        info = QLabel(f'{os_name}  ·  Host: {platform.node()}  ·  Kernel: {platform.release()}  ·  RAM: {mem_total}')
        sl.addWidget(info)
        self.pc_layout.addWidget(sys_card)

        # Mounted filesystems
        mnt_lbl = QLabel('Mounted Volumes')
        mnt_lbl.setObjectName('sub')
        self.pc_layout.addWidget(mnt_lbl)
        for dev, mnt, fstype, total, used, free in read_mounts():
            card = QFrame()
            card.setObjectName('card')
            cl = QVBoxLayout(card)
            cl.setContentsMargins(12, 10, 12, 10)
            row = QHBoxLayout()
            row.addWidget(QLabel(f'{mnt}  ({dev} · {fstype})'), 1)
            row.addWidget(QLabel(f'{fmt_size(free)} free of {fmt_size(total)}'))
            open_btn = QPushButton('Open')
            open_btn.clicked.connect(lambda _=False, p=Path(mnt): self.open(p))
            row.addWidget(open_btn)
            cl.addLayout(row)
            bar = QProgressBar()
            bar.setRange(0, 100)
            bar.setValue(round(100 * used / max(1, total)))
            bar.setTextVisible(False)
            cl.addWidget(bar)
            self.pc_layout.addWidget(card)

        # Physical/virtual block devices
        blk_lbl = QLabel('Detected Block Devices (/sys/block)')
        blk_lbl.setObjectName('sub')
        self.pc_layout.addWidget(blk_lbl)
        blocks = read_block_devices()
        if blocks:
            for dev, size_b, model, rem in blocks:
                tag = 'Removable' if rem else 'Internal'
                self.pc_layout.addWidget(QLabel(f'• {dev} — {model} ({fmt_size(size_b)}, {tag})'))
        else:
            self.pc_layout.addWidget(QLabel('No block storage devices attached.'))

        self.pc_layout.addStretch()
        self.statusBar().showMessage(f'This PC · {len(blocks)} block device(s)')

    def show_trash(self):
        self.stack.setCurrentWidget(self.trash_page)
        self.address.setText('eran://trash')
        self._trash_items = list_trash()
        self.trash_table.setRowCount(len(self._trash_items))
        for r, (entry, _, orig, deleted, size) in enumerate(self._trash_items):
            self.trash_table.setItem(r, 0, QTableWidgetItem(entry.name))
            self.trash_table.setItem(r, 1, QTableWidgetItem(orig))
            self.trash_table.setItem(r, 2, QTableWidgetItem(deleted))
            self.trash_table.setItem(r, 3, QTableWidgetItem(fmt_size(size)))
        self.statusBar().showMessage(f'{len(self._trash_items)} item(s) in Trash')

    def restore_selected_trash(self):
        rows = self.trash_table.selectionModel().selectedRows()
        if not rows:
            return
        entry, info, orig, _, _ = self._trash_items[rows[0].row()]
        dest = Path(orig)
        try:
            dest.parent.mkdir(parents=True, exist_ok=True)
            if dest.exists():
                dest = dest.with_name(f'{dest.stem}_restored{dest.suffix}')
            shutil.move(str(entry), str(dest))
            if info.exists():
                info.unlink()
            self.show_trash()
        except OSError as e:
            QMessageBox.warning(self, 'Restore', str(e))

    def purge_selected_trash(self):
        rows = self.trash_table.selectionModel().selectedRows()
        if not rows:
            return
        entry, info, _, _, _ = self._trash_items[rows[0].row()]
        if QMessageBox.question(self, 'Delete Permanently', f'Permanently delete {entry.name}?',
                                QMessageBox.Yes | QMessageBox.No, QMessageBox.No) != QMessageBox.Yes:
            return
        try:
            if entry.is_dir() and not entry.is_symlink():
                shutil.rmtree(entry)
            else:
                entry.unlink()
            if info.exists():
                info.unlink()
            self.show_trash()
        except OSError as e:
            QMessageBox.warning(self, 'Delete', str(e))

    def empty_trash(self):
        items = list_trash()
        if not items:
            return
        if QMessageBox.question(self, 'Empty Trash', f'Permanently delete all {len(items)} item(s)?',
                                QMessageBox.Yes | QMessageBox.No, QMessageBox.No) != QMessageBox.Yes:
            return
        for entry, info, _, _, _ in items:
            try:
                if entry.is_dir() and not entry.is_symlink():
                    shutil.rmtree(entry)
                else:
                    entry.unlink()
                if info.exists():
                    info.unlink()
            except OSError:
                pass
        self.show_trash()

    def selected_path(self):
        idx = self.view.currentIndex()
        if idx.isValid():
            return Path(self.model.filePath(idx))
        return None

    def context_menu(self, pos):
        p = self.selected_path()
        menu = QMenu(self)
        if p and p.exists():
            menu.addAction('Open', lambda: self.open(p))
            menu.addAction('Copy', lambda: self._set_clip('copy', p))
            menu.addAction('Cut', lambda: self._set_clip('cut', p))
            menu.addAction('Rename', lambda: self.rename_item(p))
            menu.addAction('Move to Trash', lambda: self.trash_item(p))
            menu.addAction('Properties', lambda: self.show_properties(p))
            menu.addSeparator()
        if self.clipboard and self.clipboard[1].exists():
            menu.addAction(f'Paste {self.clipboard[1].name}', self.paste_item)
        menu.addAction('New Folder', self.folder)
        menu.addAction('New Text File', lambda: self.edit(None))
        menu.exec_(self.view.viewport().mapToGlobal(pos))

    def _set_clip(self, mode, path):
        self.clipboard = (mode, path)
        self.statusBar().showMessage(f'{mode.title()}: {path.name}')

    def paste_item(self):
        if not self.clipboard:
            return
        mode, src = self.clipboard
        if not src.exists():
            return
        dest = self.path / src.name
        if dest.exists():
            dest = self.path / f'{src.stem}_copy{src.suffix}'
        try:
            if mode == 'copy':
                if src.is_dir():
                    shutil.copytree(src, dest)
                else:
                    shutil.copy2(src, dest)
            else:
                shutil.move(str(src), str(dest))
                self.clipboard = None
        except OSError as e:
            QMessageBox.warning(self, 'Paste', str(e))

    def rename_item(self, p: Path):
        name, ok = QInputDialog.getText(self, 'Rename', 'New name', text=p.name)
        if ok and name and name not in ('.', '..') and '/' not in name:
            try:
                p.rename(p.with_name(name))
            except OSError as e:
                QMessageBox.warning(self, 'Rename', str(e))

    def trash_item(self, p: Path):
        if QMessageBox.question(self, 'Move to Trash', f'Move "{p.name}" to Eran Trash?',
                                QMessageBox.Yes | QMessageBox.No, QMessageBox.Yes) != QMessageBox.Yes:
            return
        try:
            move_to_trash(p)
        except OSError as e:
            QMessageBox.warning(self, 'Trash', str(e))

    def show_properties(self, p: Path):
        try:
            st = p.lstat()
            kind = 'Symlink' if p.is_symlink() else 'Folder' if p.is_dir() else 'File'
            mtime = datetime.datetime.fromtimestamp(st.st_mtime).strftime('%Y-%m-%d %H:%M:%S')
            QMessageBox.information(
                self, 'Properties',
                f'Name: {p.name}\nPath: {p}\nType: {kind}\nSize: {fmt_size(st.st_size)}\n'
                f'Mode: {oct(st.st_mode & 0o777)}\nModified: {mtime}'
            )
        except OSError as e:
            QMessageBox.warning(self, 'Properties', str(e))

    def folder(self):
        if self.stack.currentWidget() != self.view:
            self.open(Path.home())
        name, ok = QInputDialog.getText(self, 'New folder', 'Name')
        if ok and name and name not in ('.', '..') and '/' not in name:
            try:
                (self.path / name).mkdir()
            except OSError as e:
                QMessageBox.warning(self, 'Create folder', str(e))

    def open(self, path: Path, record=True):
        if path.is_dir():
            if record and self.stack.currentWidget() == self.view and self.path != path.absolute():
                self.history.append(self.path)
            self.stack.setCurrentWidget(self.view)
            self.path = path.absolute()
            self.address.setText(str(self.path))
            self.view.setRootIndex(self.model.setRootPath(str(self.path)))
            usage = shutil.disk_usage(path)
            self.statusBar().showMessage(f'{usage.free / 2**20:.0f} MiB free of {usage.total / 2**20:.0f} MiB')
        elif path.is_file() and path.suffix.lower() in {'.png', '.jpg', '.jpeg', '.bmp', '.gif', '.webp', '.svg'}:
            import subprocess
            cmd = ['/usr/bin/eran-photos', str(path)] if Path('/usr/bin/eran-photos').exists() else [
                sys.executable, str(Path(__file__).resolve().parents[1] / 'applications/eran-photos/photos.py'), str(path)
            ]
            subprocess.Popen(cmd, start_new_session=True)
        elif path.is_file() and path.stat().st_size <= 8 * 1024**2 and not str(path.resolve()).startswith(('/proc/', '/sys/', '/dev/')):
            try:
                self.edit(path)
            except (UnicodeError, OSError) as e:
                QMessageBox.warning(self, 'Open text', str(e))
        else:
            QMessageBox.information(self, 'Eran Files', 'Select a folder or a regular text file up to 8 MiB.')

    def edit(self, path):
        win = QMainWindow()
        win.setStyleSheet(STYLE)
        current_path = path
        win.setWindowTitle(path.name if path else 'New text')
        text = QPlainTextEdit(path.read_text() if path else '')
        text.setFont(QFont('DejaVu Sans Mono', 11))
        win.setCentralWidget(text)

        def save():
            nonlocal current_path
            target = current_path
            if target is None:
                name, _ = QFileDialog.getSaveFileName(win, 'Save as', str(self.path / 'Note.txt'))
                if not name:
                    return
                target = Path(name)
            try:
                target.write_text(text.toPlainText())
                current_path = target
                win.setWindowTitle(target.name)
                text.document().setModified(False)
            except OSError as e:
                QMessageBox.warning(win, 'Save', str(e))

        def save_as():
            nonlocal current_path
            name, _ = QFileDialog.getSaveFileName(win, 'Save as', str(current_path or self.path / 'Note.txt'))
            if name:
                current_path = Path(name)
                save()

        def closing(event):
            if text.document().isModified() and QMessageBox.question(
                win, 'Close', 'Discard unsaved changes?', defaultButton=QMessageBox.No
            ) != QMessageBox.Yes:
                event.ignore()

        win.closeEvent = closing
        tb = win.addToolBar('Text')
        tb.addAction('Save', save).setShortcut('Ctrl+S')
        tb.addAction('Save as…', save_as)
        win.resize(640, 440)
        win.show()
        self.children_windows.append(win)
        return win


if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    arg = sys.argv[1] if len(sys.argv) > 1 else None
    if arg == '--editor':
        files = Files()
        editor = files.edit(None)
    else:
        files = Files(arg)
        files.show()
    sys.exit(app.exec_())
