#!/usr/bin/python3
"""Offscreen tests for Eran OS 2.0 Phase 3 applications."""
import os
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

os.environ['QT_QPA_PLATFORM'] = 'offscreen'
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'desktop'))
sys.path.insert(0, str(ROOT / 'applications/eran-task-manager'))
sys.path.insert(0, str(ROOT / 'applications/eran-device-manager'))
sys.path.insert(0, str(ROOT / 'applications/eran-calculator'))
sys.path.insert(0, str(ROOT / 'applications/eran-ai'))
sys.path.insert(0, str(ROOT / 'applications/eran-updater'))
sys.path.insert(0, str(ROOT / 'applications/eran-photos'))
sys.path.insert(0, str(ROOT / 'applications/eran-installer'))

from PyQt5.QtWidgets import QTabWidget, QApplication, QPlainTextEdit, QAction
from unittest.mock import patch
app = QApplication([])
app.setStyle('Fusion')

import files
import task_manager
import device_manager
import calculator
import eran_ai
import updater
import photos
import installer


def test_files_this_pc_and_trash():
    with TemporaryDirectory() as tmp:
        old_home = os.environ.get('HOME')
        os.environ['HOME'] = tmp
        try:
            sample = Path(tmp) / 'hello.txt'
            sample.write_text('eran-test')
            f = files.Files()
            f.show_this_pc()
            assert f.stack.currentWidget() == f.pc_page
            assert len(files.read_mounts()) >= 1

            files.move_to_trash(sample)
            assert not sample.exists()
            f.show_trash()
            assert f.trash_table.rowCount() == 1
            f.trash_table.selectRow(0)
            f.restore_selected_trash()
            assert sample.exists() and sample.read_text() == 'eran-test'

            files.move_to_trash(sample)
            f.show_trash()
            assert f.trash_table.rowCount() == 1
            # Test non-interactive empty check via list_trash + purge logic
            for entry, info, _, _, _ in files.list_trash():
                entry.unlink()
                info.unlink()
            assert files.list_trash() == []
            f.close()
        finally:
            if old_home is not None:
                os.environ['HOME'] = old_home
    print('PASS: Eran Files (This PC, Trash, Restore, Purge)')


def test_editor():
    with TemporaryDirectory() as temp:
        target=Path(temp)/'note.txt'
        browser=files.Files()
        editor=browser.edit(None)
        text=editor.findChild(QPlainTextEdit)
        text.insertPlainText('Afterglow • नमस्ते')
        save=next(action for action in editor.findChildren(QAction) if action.text()=='Save')
        with patch.object(files.QFileDialog,'getSaveFileName',return_value=(str(target),'')):
            save.trigger()
        assert target.read_text()=='Afterglow • नमस्ते'
        assert not text.document().isModified()
        text.insertPlainText('!')
        save.trigger()
        assert target.read_text().endswith('!')
        editor.close()
        browser.close()
    print('PASS: Text Editor saved UTF-8 on first and subsequent saves')


def test_task_manager():
    tm = task_manager.TaskManager()
    assert str(os.getpid()) in {tm.table.item(r, 0).text() for r in range(tm.table.rowCount())}
    assert tm.res_table.rowCount() >= 3
    tm.search.setText('python')
    tm.apply_filter()
    visible = sum(1 for r in range(tm.table.rowCount()) if not tm.table.isRowHidden(r))
    assert visible >= 1
    tm.close()
    print(f'PASS: Eran Task Manager ({tm.table.rowCount()} live processes)')


def test_device_manager():
    dm = device_manager.DeviceManager()
    assert len(dm.sections) == 7
    titles = [t for t, _ in dm.sections]
    assert 'System & CPU' in titles and 'PCI Devices' in titles and 'Storage & Drives' in titles
    assert all(body.strip() for _, body in dm.sections)
    dm.close()
    print('PASS: Eran Device Manager (7 live hardware sections)')


def test_calculator():
    assert calculator.safe_eval('2 + 3 * 4') == 14
    assert calculator.safe_eval('sqrt(16) + 2^3') == 12
    assert calculator.safe_eval('2^3^2') == 512
    assert calculator.safe_eval('-2^2') == -4
    assert calculator.safe_eval('2^-1') == 0.5
    assert round(calculator.safe_eval('sin(90)'), 6) == 1.0
    assert round(calculator.safe_eval('cos(0) + log(100)'), 6) == 3.0
    for bad in ('__import__("os")', '1 / 0', 'sqrt(-1)'):
        try:
            calculator.safe_eval(bad)
            raise AssertionError(f'Unsafe or invalid eval allowed: {bad}')
        except ValueError:
            pass
    c = calculator.Calculator()
    for tok in ('7', '×', '6', '='):
        c.press(tok)
    assert c.display.text() == '42'
    c.close()
    print('PASS: Eran Calculator (C parser & UI)')


def test_native_cli():
    import subprocess
    cli = ROOT / 'native/eran-sys'
    assert cli.exists()
    out = subprocess.check_output([str(cli), 'calc', '2 + 3 * 4'], text=True).strip()
    assert out == '14'
    mem = subprocess.check_output([str(cli), 'mem'], text=True)
    assert 'RAM:' in mem
    ps = subprocess.check_output([str(cli), 'ps'], text=True)
    assert str(os.getpid()) in ps
    devs = subprocess.check_output([str(cli), 'devices'], text=True)
    assert '=== System & CPU ===' in devs
    print('PASS: Native C CLI (eran-sys calc/mem/ps/devices)')


def test_installer_helpers():
    assert installer.part_path('/dev/vda', 1) == '/dev/vda1'
    assert installer.part_path('/dev/nvme0n1', 2) == '/dev/nvme0n1p2'
    disks = installer.list_target_disks()
    assert isinstance(disks, list)
    w = installer.create_installer_window()
    assert w.disk_box.count() >= 1
    w.close()
    print(f'PASS: Eran Installer GUI & helpers ({len(disks)} block disk(s) detected on host)')


def test_eran_ai():
    assert 'RAM:' in eran_ai.answer_query('system status')
    assert 'IPv4' in eran_ai.answer_query('network')
    assert 'Block devices' in eran_ai.answer_query('storage')
    launched = []
    reply = eran_ai.answer_query('open calculator', lambda cmd: (launched.append(cmd) or True, ''))
    assert 'Launched' in reply and launched == [['eran-calculator']]
    win = eran_ai.EranAssistant()
    win.ask('shortcuts')
    assert 'Ctrl+K' in win.transcript.toPlainText()
    win.close()
    print('PASS: Eran Assistant (system queries, launcher, UI)')


def test_updater_and_photos():
    with TemporaryDirectory() as tmp:
        old_home = os.environ.get('HOME')
        os.environ['HOME'] = tmp
        try:
            created = updater.repair_user_environment()
            assert any(p.endswith('Desktop') for p in created)
            bundle = updater.export_support_bundle(Path(tmp) / 'bundle.txt')
            assert bundle.exists() and '=== Kernel ===' in bundle.read_text()
            u = updater.UpdaterWindow()
            assert u.pkg_table.rowCount() >= 1
            u.show()
            app.processEvents()
            tabs=u.findChild(QTabWidget)
            bar=tabs.tabBar()
            for i in range(tabs.count()):
                assert bar.fontMetrics().horizontalAdvance(tabs.tabText(i)) + 30 <= bar.tabRect(i).width()
            tabs.setCurrentIndex(1)
            assert u.rec_log.isVisible()
            u.close()
        finally:
            if old_home is not None:
                os.environ['HOME'] = old_home

    p = photos.PhotosWindow(str(ROOT / 'desktop/assets/afterglow.png'))
    assert not p.pixmap.isNull()
    p.zoom(1.25)
    assert p.scale > 1.0
    p.rotate()
    assert p.angle == 90
    p.step(1)
    assert p.current is not None
    p.close()
    print('PASS: Eran Updater & Recovery + Eran Photos (zoom, rotate, cycle)')


if __name__ == '__main__':
    test_files_this_pc_and_trash()
    test_editor()
    test_task_manager()
    test_device_manager()
    test_calculator()
    test_native_cli()
    test_eran_ai()
    test_updater_and_photos()
    test_installer_helpers()
