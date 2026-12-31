#!/usr/bin/python3
"""Eran Photos — Image viewer with zoom, rotation, folder browsing, and wallpaper setter."""
import sys
from pathlib import Path
from PyQt5.QtCore import Qt, QSettings
from PyQt5.QtGui import QIcon, QPixmap, QTransform
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QLabel, QScrollArea, QFileDialog, QMessageBox
)

IMAGE_EXTS = {'.png', '.jpg', '.jpeg', '.bmp', '.gif', '.webp', '.svg'}

STYLE = """
QMainWindow, QWidget { background: #141728; color: #f5f6ff; font-family: "Inter", "DejaVu Sans"; font-size: 13px; }
QToolBar { background: #1b1f34; border: 0; border-bottom: 1px solid #2d3352; spacing: 6px; padding: 6px; }
QToolButton { background: #292f4d; color: #ffffff; border: 0; border-radius: 7px; padding: 6px 11px; font-weight: 500; }
QToolButton:hover { background: #384066; }
QScrollArea { border: 0; background: #101220; }
QStatusBar { background: #191d31; color: #b8c0de; border-top: 1px solid #2b304d; }
"""


class PhotosWindow(QMainWindow):
    def __init__(self, initial_path=None):
        super().__init__()
        self.setWindowTitle('Eran Photos')
        self.resize(840, 560)
        icon_p = Path('/usr/share/eran/assets/photos.svg')
        if not icon_p.exists():
            icon_p = Path(__file__).resolve().parents[2] / 'desktop/assets/photos.svg'
        if icon_p.exists():
            self.setWindowIcon(QIcon(str(icon_p)))
        self.setStyleSheet(STYLE)

        self.current = None
        self.pixmap = QPixmap()
        self.scale = 1.0
        self.angle = 0

        tb = self.addToolBar('Photos')
        tb.setMovable(False)
        for label, fn in [
            ('Open…', self.choose_file),
            ('Prev', lambda: self.step(-1)),
            ('Next', lambda: self.step(1)),
            ('Zoom +', lambda: self.zoom(1.25)),
            ('Zoom -', lambda: self.zoom(0.8)),
            ('Reset', self.reset_view),
            ('Rotate', self.rotate),
            ('Set Wallpaper', self.set_wallpaper),
        ]:
            tb.addAction(label, fn)

        self.view = QLabel('Open an image file to view.')
        self.view.setAlignment(Qt.AlignCenter)
        self.scroll = QScrollArea()
        self.scroll.setWidgetResizable(True)
        self.scroll.setWidget(self.view)
        self.setCentralWidget(self.scroll)

        if initial_path and Path(initial_path).is_file():
            self.load(Path(initial_path))
        else:
            sample = Path('/usr/share/eran/assets/afterglow.png')
            if not sample.exists():
                sample = Path(__file__).resolve().parents[2] / 'desktop/assets/afterglow.png'
            if sample.exists():
                self.load(sample)

    def load(self, path: Path):
        pm = QPixmap(str(path))
        if pm.isNull():
            QMessageBox.warning(self, 'Eran Photos', f'Unable to decode image: {path}')
            return False
        self.current = path.resolve()
        self.pixmap = pm
        self.scale = 1.0
        self.angle = 0
        self.setWindowTitle(f'Eran Photos — {self.current.name}')
        self.render()
        return True

    def render(self):
        if self.pixmap.isNull():
            return
        pm = self.pixmap
        if self.angle:
            pm = pm.transformed(QTransform().rotate(self.angle), Qt.SmoothTransformation)
        w = max(1, round(pm.width() * self.scale))
        h = max(1, round(pm.height() * self.scale))
        self.view.setPixmap(pm.scaled(w, h, Qt.KeepAspectRatio, Qt.SmoothTransformation))
        size_kb = self.current.stat().st_size / 1024 if self.current and self.current.exists() else 0
        self.statusBar().showMessage(
            f'{self.current.name}  ·  {self.pixmap.width()}×{self.pixmap.height()}  ·  {round(self.scale * 100)}%  ·  {size_kb:.1f} KiB'
        )

    def choose_file(self):
        start = str(self.current.parent if self.current else Path.home())
        name, _ = QFileDialog.getOpenFileName(self, 'Open Image', start, 'Images (*.png *.jpg *.jpeg *.svg *.bmp *.gif *.webp)')
        if name:
            self.load(Path(name))

    def step(self, delta):
        if not self.current:
            return
        peers = sorted(p for p in self.current.parent.iterdir() if p.is_file() and p.suffix.lower() in IMAGE_EXTS)
        if not peers or self.current not in peers:
            return
        idx = (peers.index(self.current) + delta) % len(peers)
        self.load(peers[idx])

    def zoom(self, factor):
        self.scale = max(0.1, min(6.0, self.scale * factor))
        self.render()

    def reset_view(self):
        self.scale = 1.0
        self.angle = 0
        self.render()

    def rotate(self):
        self.angle = (self.angle + 90) % 360
        self.render()

    def set_wallpaper(self):
        if not self.current:
            return
        cfg = QSettings('Eran', 'Desktop')
        cfg.setValue('wall', str(self.current))
        cfg.sync()
        QMessageBox.information(self, 'Wallpaper Saved', f'Saved {self.current.name} as Eran Desktop wallpaper preference.')


if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    arg = sys.argv[1] if len(sys.argv) > 1 else None
    win = PhotosWindow(arg)
    win.show()
    sys.exit(app.exec_())
