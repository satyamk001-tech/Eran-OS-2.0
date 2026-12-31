from pathlib import Path
import os, sys
os.environ['QT_QPA_PLATFORM']='offscreen'
sys.path.insert(0,str(Path(__file__).parent/'desktop'))
import eran
from PyQt5.QtWidgets import QApplication, QLineEdit
from PyQt5.QtCore import Qt
from PyQt5.QtTest import QTest
app=eran.app=QApplication([])
app.setStyle('Fusion')
s=eran.Shell()
def capture(name):
    app.processEvents()
    if '--render' in sys.argv:
        assert s.wall.grab().save(name+'.png')
for svg in eran.ASSETS.glob("*.svg"):
    assert not eran.QIcon(str(svg)).pixmap(48,48).isNull(),svg
print("PASS: all Street Pop SVG assets render")
capture('Eran-Desktop')
s.dismiss()
s.commands()
field=s.popup.findChild(QLineEdit)
field.setText('quick notes')
QTest.keyClick(field,Qt.Key_Return)
from PyQt5.QtWidgets import QPlainTextEdit
pad=s.popup.findChild(QPlainTextEdit)
pad.setPlainText('draft')
s.dismiss()
s.notes()
assert s.popup.findChild(QPlainTextEdit).toPlainText()=='draft'
s.focus()
s.reset_focus(5)
s.toggle_focus()
assert s.deadline and s.left==300
s.dismiss()
s.deadline-=30
s.update_focus()
assert s.left==270
s.focus()
s.toggle_focus()
assert not s.deadline and s.left==270
s.reset_focus()
assert s.left==300
s.dismiss()
s.cycle()
assert s.wall.filename.endswith('horizon.png')
s.cycle()
assert s.wall.filename.endswith('alpine.png')
s.cycle()
assert s.wall.filename.endswith('afterglow.png')
app.processEvents()
QTest.keyClick(s.wall,Qt.Key_K,Qt.ControlModifier)
app.processEvents()
assert s.popup and s.popup.findChild(QLineEdit)
s.dismiss()
print('PASS: Ctrl+K, command selection, notes, focus timer, background countdown and wallpaper cycling')
s.settings()
capture('Eran-Settings')
s.launcher()
capture('Apps')
search=s.popup.findChild(QLineEdit)
search.setText('eran sett')
assert s.results==[None]
QTest.keyClick(search,Qt.Key_Return)
assert s.popup.isVisible()
for p in ('Desktop','System','Dock','About'):
    s.settings(p)
    app.processEvents()
for fn in (s.quick,s.power,s.calendar,s.list_windows):
    fn()
    app.processEvents()
    QTest.keyClick(s.popup,Qt.Key_Escape)
    assert not s.popup.isVisible()
s.settings('Dock')
for wh in [(1440,810),(1024,768),(800,600)]:
    s.wall.resize(*wh)
    for side in ('Left','Right','Bottom'):
        s.change('edge',side)
        for size in (36,48,56):
            s.change('size',size)
            app.processEvents()
            assert s.wall.rect().contains(s.dock.geometry()),(wh,side,s.dock.geometry())
for color in eran.COLORS:
    s.change('accent',color)
assert not s.wall.set_wall('/nonexistent.png')
assert s.wall.pic.width()>1200
assert all(not b.icon().isNull() for b in s.pinned.values())
print('PASS: settings pages, search, shortcuts, panels, 27 dock configurations and artwork')
# Exercise top-level composited surfaces, without contacting an X server or running apps.
# Check clock visibility, date, wallpaper selection, color and dock hover.
s.dismiss()
app.processEvents()
s.wall.resize(1440,810)
for mode in ('Hidden','12-hour','24-hour'):
    s.settings()
    buttons=s.popup.findChildren(eran.QPushButton)
    next(b for b in buttons if b.text()==mode).click()
    s.dismiss()
    app.processEvents()
    assert s.timeface.isVisible()==(mode!='Hidden'),mode
    assert s.clockmode==mode
s.settings()
s.popup.findChildren(eran.WallpaperTile)[1].click()
assert s.wall.filename.endswith('horizon.png')
s.popup.findChildren(eran.WallpaperTile)[0].click()
assert s.wall.filename.endswith("afterglow.png")
next(b for b in s.popup.findChildren(eran.QPushButton) if b.accessibleName()=='Pine').click()
assert s.accent=='Pine'
s.dismiss()
app.processEvents()
pin=s.pinned['files']
pin.zoom(pin.small+eran.QSize(8,8))
for _ in range(80):
    QTest.qWait(25)
    if pin.iconSize().width()==pin.small.width()+8:
        break
assert pin.iconSize().width()==pin.small.width()+8
print('PASS: clock modes, wallpaper picker, accent swatches and dock animation')
from tempfile import TemporaryDirectory
from PyQt5.QtCore import QSettings
with TemporaryDirectory() as tmp:
    QSettings.setPath(QSettings.NativeFormat,QSettings.UserScope,tmp)
    eran.output=lambda *args:''
    live=eran.Shell(True)
    live.settings()
    live.notes()
    live.popup.findChild(QPlainTextEdit).setPlainText("persistent test")
    assert live.read("quicknote",None)=="persistent test"
    live.settings()
    app.processEvents()
    for panel in (live.panel,live.dock,live.popup):
        assert panel.grab().toImage().pixelColor(15,15).alpha()>180
    live.change('accent','Rose')
    live.change('edge','Right')
    assert live.read('edge',None)=='Right'
    assert live.read('accent',None)=='Rose'
    print('PASS: top-level panel, dock, settings backgrounds and preference storage')

from unittest.mock import patch
with patch.object(eran.subprocess,'run') as run, patch.object(eran,'output',return_value='layout:     us,in'):
    eran.apply_keyboard('us,in')
    assert 'grp:alt_shift_toggle' in run.call_args.args[0]
    for code,exc in [('gb',RuntimeError),('invalid',ValueError)]:
        try:
            eran.apply_keyboard(code)
        except exc:
            continue
        raise AssertionError('Unconfirmed keyboard layout accepted')
print('PASS: keyboard command, layout verification and invalid input rejection')
