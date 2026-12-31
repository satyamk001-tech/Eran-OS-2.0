#!/usr/bin/python3
"""Eran OS 2.0 desktop. Run without --eran-session for a contained preview."""
import os
import sys, time, math
import shutil
import subprocess
import datetime
import platform
from pathlib import Path
from gi.repository import Gio
from PyQt5.QtCore import Qt, QSize, QTimer, QSettings, QPropertyAnimation, QEasingCurve, QEvent, QRectF, QPoint
from PyQt5.QtGui import QIcon, QPixmap, QPainter, QFont, QColor, QPainterPath
from PyQt5.QtWidgets import (QApplication, QWidget, QFrame, QVBoxLayout, QHBoxLayout,
    QPushButton, QLabel, QLineEdit, QScrollArea, QGridLayout, QToolButton,
    QButtonGroup, QFileDialog, QMessageBox, QSlider, QCalendarWidget, QSizePolicy)

ASSETS = Path(__file__).resolve().parent / 'assets'
PINS = [
    ('files','Files','thunar','thunar'),
    ('web','Web','firefox-esr','firefox'),
    ('photos','Photos','ristretto','ristretto'),
    ('terminal','Terminal','xfce4-terminal','xfce4-terminal'),
    ('editor','Text Editor','mousepad','mousepad'),
    ('music','Media','vlc','vlc'),
]
TOOLS = [('Wi-Fi & Ethernet','nm-connection-editor'),('Sound','pavucontrol'),
         ('Displays','xfce4-display-settings'),('Bluetooth','blueman-manager'),
         ('Power','xfce4-power-manager-settings'),('Task Manager','xfce4-taskmanager')]
RAM = os.environ.get('ERAN_RAM') == '1'
KEYBOARDS = {'us':'English (US)', 'gb':'English (UK)', 'us,in':'English + Hindi (InScript)'}
def apply_keyboard(layout):
    if layout not in KEYBOARDS:
        raise ValueError('Unsupported keyboard layout')
    cmd=['setxkbmap','-layout',layout,'-option','']
    if ',' in layout:
        cmd.extend(['-option','grp:alt_shift_toggle'])
    subprocess.run(cmd,check=True,timeout=5,capture_output=True)
    current=output('setxkbmap','-query')
    if not any(line.split(':',1)[-1].strip()==layout for line in current.splitlines() if line.startswith('layout:')):
        raise RuntimeError('The X server did not confirm the selected layout.')

if RAM:
    PINS = [('files','Eran Files','eran-files','eran-files'),
            ('terminal','Terminal','eran-terminal','xterm'),
            ('monitor','Task Manager','eran-task-manager','eran-task-manager'),
            ('calc','Calculator','eran-calculator','eran-calculator')]
    TOOLS = [('This PC','eran-files --this-pc'),
             ('Eran Trash','eran-files --trash'),
             ('Task Manager','eran-task-manager'),
             ('Device Manager','eran-device-manager'),
             ('Calculator','eran-calculator'),
             ('Terminal','eran-terminal')]
COLORS = {'Ember':'#da542a','Ocean':'#307ce5','Iris':'#8369ed','Berry':'#bc4996','Rose':'#d84b65','Amber':'#d06724','Pine':'#198964','Lagoon':'#148eac'}
ICONS = {'apps': 'M12 2 21 7 12 12 3 7Z M3 12l9 5 9-5M3 17l9 5 9-5', 'wifi': 'M2 8Q12 0 22 8M5 12q7-6 14 0M9 16q3-3 6 0M12 19v1', 'sound': 'M3 9h4l4-4v14l-4-4H3Z M15 10v4 M19 7v10M22 11v2', 'control': 'M3 7H12M18 7h3M3 17h3M12 17h9M12 4h6v6h-6ZM6 14h6v6H6Z', 'power': 'M12 3v8M8 5 4 9v7l5 5h6l5-5V9l-4-4', 'desktop': 'M3 4h18v14H3Z M3 15l6-6 5 5 3-3 4 4M9 21h6', 'dock': 'M4 5h16M2 11h20v9H2Z M7 15v1m5-1v1m5-1v1', 'info': 'M12 2 21 7V17L12 22 3 17V7Z M12 8v.2M12 12v4', 'close': 'M7 7l10 10M17 7 7 17', 'lock': 'M5 11h14v10H5Z M8 11V7a4 4 0 1 1 8 0v4M12 15v2', 'search': 'M16 10a6.5 6.5 0 1 1-13 0a6.5 6.5 0 1 1 13 0M14 15l6 6M20 2v5M17.5 4.5h5', 'target': 'M9 3H4v5m11-5h5v5M4 16v5h5m11-5v5h-5M16 12a4 4 0 1 1-8 0a4 4 0 1 1 8 0', 'pen': 'M4 3h16v12l-6 6H4ZM14 21v-6h6M8 8h8M8 12h3', 'swap': 'M4 10a8 8 0 0 1 14-3l2 2V4M20 9h-5M20 14a8 8 0 0 1-14 3l-2-2v5M4 15h5'}
APP_MAP = [
    (token,art) for art,tokens in {
        'files':'thunar nautilus dolphin filemanager eran-files this pc', 'terminal':'terminal xterm console',
        'web':'chrom firefox browser epiphany', 'editor':'mousepad gedit editor kate code',
        'photos':'ristretto gimp inkscape image photo eran-photos', 'music':'vlc player music',
        'calc':'calc qalculate calculator', 'archive':'archive roller unzip trash', 'monitor':'taskmanager monitor task',
        'store':'synaptic software package update updater', 'pdf':'evince document pdf',
        'radio':'network blueman bluetooth device hardware', 'audio':'audio pavucontrol volume sound',
        'focus':'timer clock', 'calendar':'calendar', 'notes':'note',
        'eran':'install assistant eran-ai',
        'settings':'setting control config manager'
    }.items() for token in tokens.split()
]
def icon(name):
    if name not in ICONS:
        return QIcon(str(ASSETS / (name+'.svg')))
    return QIcon(str(ASSETS/('ui-'+name+'.svg')))

def box(parent=None, vertical=False, margin=0, gap=6):
    layout = (QVBoxLayout if vertical else QHBoxLayout)(parent)
    layout.setContentsMargins(margin,margin,margin,margin)
    layout.setSpacing(gap)
    return layout

def label(text, role=''):
    item = QLabel(text)
    item.setTextFormat(Qt.PlainText)
    item.setObjectName(role)
    return item

def button(title, action, image=None, role='', size=18):
    b = QPushButton(title)
    b.setCursor(Qt.PointingHandCursor)
    b.setObjectName(role)
    if image:
        b.setIcon(icon(image))
        b.setIconSize(QSize(size,size))
    b.clicked.connect(lambda checked=False:action())
    return b

def output(*args):
    try:
        return subprocess.check_output(args,timeout=1,stderr=subprocess.DEVNULL,text=True).strip()
    except (OSError, subprocess.SubprocessError):
        return ''

def frame(role):
    f = QFrame()
    f.setObjectName(role)
    return f

class Pin(QPushButton):
    def __init__(self,name,title,action,size):
        super().__init__()
        self.setObjectName('pin')
        self.setIcon(icon(name))
        self.setToolTip(title)
        self.setAccessibleName(title)
        self.setCursor(Qt.PointingHandCursor)
        self.setFixedSize(size+8,size+8)
        self.small = QSize(size,size)
        self.setIconSize(self.small)
        self.animation = QPropertyAnimation(self,b'iconSize',self)
        self.animation.setDuration(145)
        self.animation.setEasingCurve(QEasingCurve.OutCubic)
        self.clicked.connect(lambda checked=False:action())
        self.day = None
        if name=='calendar':
            self.day = label('')
            self.day.setParent(self)
            self.day.setAttribute(Qt.WA_TransparentForMouseEvents)
            self.day.setAlignment(Qt.AlignCenter)
            self.day.setStyleSheet(f'color:#090915; font-weight:700; font-size:{round(size*.38)}px')
            self.day.setGeometry(0,round(size*.15),size+8,size+4)
            self.day.setText(str(datetime.date.today().day))

    def zoom(self,target):
        self.animation.stop()
        self.animation.setStartValue(self.iconSize())
        self.animation.setEndValue(target)
        self.animation.start()

    def enterEvent(self,event):
        self.zoom(self.small+QSize(8,8))
        super().enterEvent(event)

    def leaveEvent(self,event):
        self.zoom(self.small)
        super().leaveEvent(event)

class WallpaperTile(QPushButton):
    def __init__(self,filename,title,selected,action):
        super().__init__()
        self.setAccessibleName(title)
        self.setToolTip(title)
        self.picture=QPixmap(filename)
        self.selected=selected
        self.setCursor(Qt.PointingHandCursor)
        self.setSizePolicy(QSizePolicy.Expanding,QSizePolicy.Fixed)
        self.clicked.connect(lambda:action(filename))

    def paintEvent(self,e):
        p=QPainter(self)
        p.setRenderHints(QPainter.Antialiasing|QPainter.SmoothPixmapTransform)
        region=QRectF(self.rect()).adjusted(3,3,-3,-3)
        path=QPainterPath()
        path.addRoundedRect(region,12,12)
        p.setClipPath(path)
        w,h=self.picture.width(),self.picture.height()
        scale=max(region.width()/w,region.height()/h)
        target=QRectF(0,0,w*scale,h*scale)
        target.moveCenter(region.center())
        p.drawPixmap(target,self.picture,QRectF(self.picture.rect()))
        p.setClipping(False)
        if self.selected or self.underMouse() or self.hasFocus():
            from PyQt5.QtGui import QPen
            p.setPen(QPen(QColor('#8ecaff' if self.selected else '#a6b8ca'),2))
            p.drawRoundedRect(QRectF(self.rect()).adjusted(1,1,-1,-1),14,14)

class Canvas(QWidget):
    def set_wall(self, filename):
        pic = QPixmap(filename)
        if pic.isNull():
            return False
        self.filename = filename
        self.pic = pic
        self.update()
        return True

    def paintEvent(self, event):
        p = QPainter(self)
        p.setRenderHint(QPainter.SmoothPixmapTransform)
        scale = max(self.width()/self.pic.width(), self.height()/self.pic.height())
        w,h = self.pic.width()*scale,self.pic.height()*scale
        p.drawPixmap(QRectF((self.width()-w)/2,(self.height()-h)/2,w,h),
                     self.pic,QRectF(self.pic.rect()))

class Surface(QFrame):
    def __init__(self, parent, role, kind=None):
        super().__init__(parent)
        self.setObjectName(role)
        if parent is None:
            flags = Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
            self.setWindowFlags(flags | (Qt.Tool if kind else Qt.Popup))
            if kind:
                self.setAttribute(Qt.WA_X11NetWmWindowTypeDock)
            self.setAttribute(Qt.WA_TranslucentBackground)
        self.setFocusPolicy(Qt.StrongFocus)

    def paintEvent(self,event):
        if self.isWindow():
            from PyQt5.QtWidgets import QStyleOption, QStyle
            opt = QStyleOption()
            opt.initFrom(self)
            painter = QPainter(self)
            self.style().drawPrimitive(QStyle.PE_Widget,opt,painter,self)
        else:
            super().paintEvent(event)

    def keyPressEvent(self,event):
        if event.key() == Qt.Key_Escape:
            self.hide()
        else:
            super().keyPressEvent(event)

from PyQt5.QtCore import QObject
class Visibility(QObject):
    def eventFilter(self,obj,event):
        if event.type()==QEvent.Hide:
            QTimer.singleShot(0,self.restore)
        return False

class Shell:
    def __init__(self,session=False):
        self.session = session
        self.observer = Visibility()
        self.observer.restore = self.restore_clock
        self.cfg = QSettings('Eran','Desktop') if session else None
        self.keyboard = 'us'
        self.keyboard_error = ''
        if RAM and session:
            self.set_keyboard(self.read('keyboard','us'))
        self.accent = self.read('accent','Ember')
        self.edge = self.read('edge','Bottom')
        self.size = int(self.read('size',48))
        self.wall = Canvas()
        self.wall.setFocusPolicy(Qt.StrongFocus)
        self.wall.setWindowTitle('Eran Desktop' if session else 'Eran OS 2.0 • Desktop preview')
        if session:
            self.wall.setWindowFlags(Qt.FramelessWindowHint | Qt.WindowStaysOnBottomHint | Qt.Tool)
            self.wall.setAttribute(Qt.WA_X11NetWmWindowTypeDesktop)
        self.parent = None if session else self.wall
        self.default = str(ASSETS/'afterglow.png')
        self.clockmode = self.read('clockmode','24-hour')
        self.timeface = button('',self.calendar,None,'timeface')
        self.dateface = button('',self.calendar,None,'dateface')
        for b in (self.timeface,self.dateface):
            b.setParent(self.wall)
            b.setFocusPolicy(Qt.NoFocus)
            b.setAccessibleName('Open calendar')
        self.wall.set_wall(self.default)
        self.wall.set_wall(self.read('wall',self.default))
        self.wall.mousePressEvent = lambda event:self.dismiss()
        self.popup = None
        self.running = None
        self.setup_tools()
        self.apply_style()
        self.panel = Surface(self.parent,'panel','top')
        self.make_panel()
        self.dock = None
        self.make_dock()
        if session:
            app.primaryScreenChanged.connect(lambda *args:self.place())
            app.primaryScreen().geometryChanged.connect(lambda *args:self.place())
        else:
            self.wall.resize(1440,810)
            self.wall.setMinimumSize(760,540)
            self.wall.resizeEvent = lambda e:self.place()
        self.wall.show()
        self.place()
        self.tick()
        self.timer = QTimer()
        self.timer.timeout.connect(self.tick)
        self.timer.start(2000)
        self.catalog = Gio.AppInfoMonitor.get()
        self.catalog.connect('changed',self.refresh)
        self.refresh()

    def setup_tools(self):
        from PyQt5.QtWidgets import QShortcut
        from PyQt5.QtGui import QKeySequence
        self.note=self.read('quicknote','')
        self.length=1500
        self.left=self.length
        self.deadline=None
        self.tools=frame('tools')
        self.tools.setParent(self.wall)
        bar=box(self.tools,gap=3)
        bar.setContentsMargins(5,5,5,5)
        self.focus_button=button('  Focus',self.focus,'focus','chip',23)
        self.note_button=button('  Notes',self.notes,'notes','chip',23)
        self.focus_button.setFocusPolicy(Qt.ClickFocus)
        self.note_button.setFocusPolicy(Qt.ClickFocus)
        bar.addWidget(self.focus_button)
        bar.addWidget(self.note_button)
        self.minute_timer=QTimer()
        self.minute_timer.timeout.connect(self.update_focus)
        self.minute_timer.start(350)
        self.shortcuts=[]
        for seq,fn in [('Ctrl+K',self.commands),('Ctrl+Shift+N',self.notes),('Ctrl+Shift+F',self.focus)]:
            sc=QShortcut(QKeySequence(seq),self.wall)
            sc.setContext(Qt.ApplicationShortcut)
            sc.activated.connect(fn)
            self.shortcuts.append(sc)

    def update_focus(self):
        if self.deadline is not None:
            self.left=max(0,math.ceil(self.deadline-time.monotonic()))
            if not self.left:
                self.deadline=None
                QApplication.beep()
        text=f'{self.left//60:02}:{self.left%60:02}'
        self.focus_button.setText('  '+('Done' if not self.left else text if self.deadline or self.left!=self.length else 'Focus'))
        if self.popup and self.popup.isVisible() and self.popup.property('timer'):
            self.focus_value.setText(text)
            self.play.setText('Pause' if self.deadline else 'Resume' if 0<self.left<self.length else 'Start')
            self.progress.setValue(round(1000*(1-self.left/self.length)))

    def toggle_focus(self):
        if self.deadline:
            self.update_focus()
            self.deadline=None
        else:
            if not self.left:
                self.left=self.length
            self.deadline=time.monotonic()+self.left
        self.update_focus()

    def reset_focus(self,minutes=None):
        self.deadline=None
        if minutes:
            self.length=60*minutes
        self.left=self.length
        self.update_focus()

    def focus(self):
        from PyQt5.QtWidgets import QProgressBar
        body=self.open('Focus timer',400,328)
        self.popup.setProperty('timer',True)
        self.focus_value=label('','countdown')
        self.focus_value.setAlignment(Qt.AlignCenter)
        body.addWidget(self.focus_value)
        self.progress=QProgressBar()
        self.progress.setMaximum(1000)
        self.progress.setTextVisible(False)
        self.progress.setFixedHeight(6)
        body.addWidget(self.progress)
        presets=box()
        group=QButtonGroup(self.popup)
        for n in [5,15,25,50]:
            b=button(f'{n} min',lambda v=n:self.reset_focus(v))
            b.setCheckable(True)
            b.setChecked(self.length==60*n)
            group.addButton(b)
            presets.addWidget(b)
        body.addLayout(presets)
        controls=box()
        self.play=button('Start',self.toggle_focus,None,'primary')
        controls.addWidget(self.play,2)
        controls.addWidget(button('Reset',self.reset_focus),1)
        body.addLayout(controls)
        self.show()
        self.update_focus()

    def notes(self):
        from PyQt5.QtWidgets import QPlainTextEdit
        body=self.open('Quick notes',480,356)
        pad=QPlainTextEdit()
        pad.setPlaceholderText('Write something to remember…')
        pad.setPlainText(self.note)
        body.addWidget(pad)
        bar=box()
        status=label('Saved locally' if self.session else 'Preview · kept until you exit','sub')
        bar.addWidget(status)
        bar.addStretch()
        bar.addWidget(button('Copy all',lambda:app.clipboard().setText(pad.toPlainText())))
        body.addLayout(bar)
        def write_note():
            self.note=pad.toPlainText()
            self.save('quicknote',self.note)
            if self.cfg and self.cfg.status()!=QSettings.NoError:
                status.setText('Unable to save')
        pad.textChanged.connect(write_note)
        self.show()
        pad.setFocus()

    def commands(self):
        from PyQt5.QtWidgets import QListWidget
        body=self.open('Command palette',548,421)
        field=QLineEdit()
        field.setPlaceholderText('Find a command or application…')
        field.addAction(icon('search'),QLineEdit.LeadingPosition)
        body.addWidget(field)
        menu=QListWidget()
        body.addWidget(menu)
        results=[]
        actions=[('Focus timer',self.focus),('Quick notes',self.notes),('Switch wallpaper',self.cycle),
                 ('Appearance',self.settings),('Dock settings',lambda:self.settings('Dock')),
                 ('Calendar',self.calendar),('Show applications',self.launcher),
                 ('Open windows',self.list_windows),('Quick settings',self.quick)]
        if RAM and self.session:
            actions.append(('Keyboard layout',lambda:self.settings('Keyboard')))
        actions.extend((a.get_display_name(),lambda appinfo=a:self.start_app(appinfo)) for a in self.apps)
        def update(text):
            menu.clear()
            results.clear()
            for title,fn in actions:
                if all(word in title.casefold() for word in text.casefold().split()):
                    menu.addItem(title)
                    results.append(fn)
            if results:
                menu.setCurrentRow(0)
            else:
                menu.addItem('No matches')
        def invoke(*args):
            pos=menu.currentRow()
            if 0<=pos<len(results):
                results[pos]()
        field.textChanged.connect(update)
        field.returnPressed.connect(invoke)
        menu.itemClicked.connect(invoke)
        menu.itemActivated.connect(invoke)
        previous=field.keyPressEvent
        def navigate(e):
            if e.key() in (Qt.Key_Up,Qt.Key_Down) and results:
                menu.setCurrentRow((menu.currentRow()+(1 if e.key()==Qt.Key_Down else -1))%len(results))
            else:
                previous(e)
        field.keyPressEvent=navigate
        update('')
        self.show()
        field.setFocus()

    def cycle(self):
        sequence=[self.default,str(ASSETS/'horizon.png'),str(ASSETS/'alpine.png')]
        i=sequence.index(self.wall.filename) if self.wall.filename in sequence else -1
        filename=sequence[(i+1)%len(sequence)]
        self.dismiss()
        if self.wall.set_wall(filename):
            self.save('wall',filename)

    def refresh(self,*args):
        self.apps = sorted((a for a in Gio.AppInfo.get_all() if a.should_show()),
                           key=lambda a:a.get_display_name().casefold())

    def read(self,key,default):
        return self.cfg.value(key,default) if self.cfg else default

    def save(self,key,value):
        if self.cfg:
            self.cfg.setValue(key,value)
            self.cfg.sync()

    def apply_style(self):
        app.setStyleSheet((ASSETS/'style.qss').read_text().replace('@accent',COLORS[self.accent]))

    def make_panel(self):
        row = box(self.panel,gap=4)
        row.setContentsMargins(13,0,13,0)
        row.addWidget(button('  Eran OS',self.settings,'mark','brand',23))
        row.addSpacing(6)
        row.addWidget(button('Applications',self.launcher,None,'plain'))
        self.windows = button('Windows',self.list_windows,None,'plain')
        row.addWidget(self.windows)
        self.find=button('  Search    Ctrl K',self.commands,'search','command',15)
        self.find.setParent(self.panel)
        self.find.show()
        row.addStretch()
        self.battery = label('')
        row.addWidget(self.battery)
        for title,action,name in [('Switch wallpaper',self.cycle,'swap'),('Network',lambda:self.run('xfce4-terminal','-x','nmtui'),'wifi'),
                                  ('Volume',lambda:self.run('pavucontrol'),'sound'),
                                  ('Quick settings',self.quick,'control'),
                                  ('Power',self.power,'power')]:
            if RAM and name in ('wifi','sound'): continue
            b = button('',action,name,'plain',18)
            b.setToolTip(title)
            b.setAccessibleName(title)
            row.addWidget(b)
        self.clock = button('',self.calendar,None,'plain')
        row.addWidget(self.clock)
        self.clock.show()

    def make_dock(self):
        if self.dock:
            self.dock.hide()
            self.dock.deleteLater()
        self.dock = Surface(self.parent,'dock','dock')
        limit = (self.wall.height()-98)//9-10 if self.edge!='Bottom' else self.size
        unit = max(30,min(self.size,limit))
        row = box(self.dock,self.edge!='Bottom',8,2)
        items = [('grid','Applications',self.launcher)]
        for name,title,exe,wm in PINS:
            if name=='terminal':
                items.append(('calendar','Calendar',self.calendar))
            items.append((name,title,lambda e=exe,w=wm:self.focus_or_start(e,w)))
        items.append(('settings','Eran Settings',self.settings))
        self.pinned = {}
        for name,title,action in items:
            if name in ('files','settings'):
                line = frame('divider')
                line.setFixedSize(1,32) if self.edge=='Bottom' else line.setFixedSize(32,1)
                row.addSpacing(4)
                row.addWidget(line,0,Qt.AlignCenter)
                row.addSpacing(4)
            b = Pin(name,title,action,unit)
            row.addWidget(b)
            self.pinned[name] = b

    def place(self):
        if self.session:
            self.wall.setGeometry(app.primaryScreen().geometry())
        r = self.wall.geometry() if self.session else self.wall.rect()
        x,y,w,h = r.x(),r.y(),r.width(),r.height()
        self.panel.setGeometry(x,y,w,38)
        self.find.setGeometry((w-166)//2,4,166,30)
        self.find.setVisible(w>800)
        self.windows.setVisible(w>=970)
        self.battery.setVisible(w>=970)
        self.panel.show()
        self.panel.raise_()
        if self.edge!='Bottom' and self.pinned['grid'].small.width()!=max(30,min(self.size,(h-98)//9-10)):
            self.make_dock()
        self.dock.adjustSize()
        dw,dh = self.dock.width(),self.dock.height()
        if self.edge=='Bottom':
            self.dock.move(x+(w-dw)//2,y+h-dh-14)
        else:
            self.dock.move(x+(14 if self.edge=='Left' else w-dw-14),y+(h-dh+38)//2)
        self.dock.show()
        self.dock.raise_()
        self.center_clock()
        if self.session:
            for win,values in [(self.panel,[0,0,38,0]),(self.dock,[
                    dw+22 if self.edge=='Left' else 0,dw+22 if self.edge=='Right' else 0,
                    0,dh+22 if self.edge=='Bottom' else 0])]:
                output('xprop','-id',str(int(win.winId())),'-f','_NET_WM_STRUT','32c',
                       '-set','_NET_WM_STRUT',', '.join(map(str,values)))

    def center_clock(self):
        w,h=self.wall.width(),self.wall.height()
        d=max(64,min(160,round(min(h*.15,w*.093))))
        x=max(round(.068*w),116 if self.edge=='Left' else 30)
        y=round(h*.139)
        self.timeface.setStyleSheet(f'font-size:{d}px; font-weight:700; letter-spacing:-{d//16}px; text-align:left;')
        self.dateface.setStyleSheet(f'font-size:{max(12,d//8)}px; font-weight:600; letter-spacing:2px; text-align:left;')
        self.dateface.setGeometry(x+3,y,4*d,round(d*.29))
        self.timeface.setGeometry(x-2,y+round(d*.22),4*d,round(d*1.17))
        self.tools.setGeometry(x+3,y+round(1.45*d) if self.clockmode!='Hidden' else y,215,46)
        covered=bool(self.popup and self.popup.isVisible() and self.popup.width()>380)
        for b in (self.timeface,self.dateface):
            b.setVisible(self.clockmode!='Hidden' and not covered)
        self.tools.setVisible(not covered)

    def tick(self):
        now=datetime.datetime.now()
        self.clock.setText(now.strftime('%H:%M' if self.clockmode!='12-hour' else '%I:%M %p'))
        self.timeface.setText(now.strftime('%I:%M' if self.clockmode=='12-hour' else '%H:%M'))
        self.dateface.setText(now.strftime('%A   /   %d %b').upper())
        self.pinned['calendar'].day.setText(str(now.day))
        if not self.session:
            return
        for source in Path('/sys/class/power_supply').glob('BAT*/capacity'):
            try:
                self.battery.setText(source.read_text().strip()+'%')
                break
            except OSError:
                continue
        self.running = output('wmctrl','-lx').lower().splitlines()
        for name,title,exe,wm in PINS:
            active = bool(self.matches(wm))
            self.pinned[name].setStyleSheet('border-bottom: 2px solid white;' if active else '')

    def matches(self,wm):
        return [s.split()[0] for s in self.running or [] if len(s.split())>2 and wm in s.split()[2]]

    def list_windows(self):
        layout = self.open('Open windows',410,340,'left')
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        content = QWidget()
        items = box(content,True)
        lines = output('wmctrl','-l').splitlines() if self.session else []
        for line in lines:
            parts = line.split(None,3)
            if len(parts)<4 or parts[1]=='-1' or not parts[3].strip():
                continue
            b = button('',lambda key=parts[0]:self.select_window(key))
            b.setText(b.fontMetrics().elidedText(parts[3],Qt.ElideRight,300))
            b.setToolTip(parts[3])
            items.addWidget(b)
        if items.count()==0:
            items.addWidget(label('No open windows','sub'))
        items.addStretch()
        scroll.setWidget(content)
        layout.addWidget(scroll)
        self.show()

    def select_window(self,key):
        self.dismiss()
        if self.session:
            output('wmctrl','-ia',key)

    def focus_or_start(self,exe,wm):
        self.dismiss()
        self.tick()
        ids = self.matches(wm)
        if ids:
            output('wmctrl','-ia',ids[-1])
        else:
            self.run(exe)

    def run(self,*cmd):
        self.dismiss()
        if self.session and cmd[0]=='i3lock' and Path('/run/live/medium').exists():
            QMessageBox.information(self.wall,'Live session','Screen locking is available after installation with a personal password.')
            return
        if not self.session:
            QMessageBox.information(self.wall,'Desktop preview','In an Eran session this opens '+cmd[0]+'.')
            return
        try:
            subprocess.Popen(cmd,start_new_session=True)
        except OSError as e:
            QMessageBox.warning(None,'Unable to start',str(e))

    def restore_clock(self):
        if self.wall.isVisible() and (not self.popup or not self.popup.isVisible() or self.popup.width()<=380):
            self.center_clock()

    def dismiss(self):
        if self.popup:
            self.popup.hide()
            self.popup.deleteLater()
            self.popup = None

    def open(self,title,w,h,align='center'):
        self.dismiss()
        self.popup = Surface(self.parent,'popup')
        win = self.popup
        r = self.wall.geometry() if self.session else self.wall.rect()
        w,h = min(w,r.width()-32),min(h,r.height()-60)
        x = {'center':(r.width()-w)//2,'right':r.width()-w-14,'left':14}[align]
        y = max(44,(r.height()-h-30)//2) if align=='center' else 46
        win.setGeometry(r.x()+x,r.y()+y,w,h)
        layout = box(win,True,21,14)
        row = box()
        row.addWidget(label(title,'title'))
        row.addStretch()
        close = button('',self.dismiss,'close','round',16)
        close.setAccessibleName('Close')
        row.addWidget(close)
        layout.addLayout(row)
        return layout

    def show(self):
        if self.popup.width()>380:
            self.timeface.hide()
            self.dateface.hide()
            self.tools.hide()
            self.popup.installEventFilter(self.observer)
        self.popup.show()
        self.popup.raise_()
        self.popup.setFocus()

    def launcher(self):
        layout = self.open('Applications',704,506)
        search = QLineEdit()
        search.setPlaceholderText('Search applications')
        search.addAction(icon('search'),QLineEdit.LeadingPosition)
        layout.addWidget(search)
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        layout.addWidget(scroll)
        def populate(query):
            content = QWidget()
            grid = QGridLayout(content)
            grid.setAlignment(Qt.AlignTop)
            entries = [a for a in self.apps if query.casefold() in a.get_display_name().casefold()]
            if 'eran settings'.startswith(query.casefold()):
                entries.insert(0,None)
            for i,a in enumerate(entries):
                b = QToolButton()
                title = a.get_display_name() if a else 'Eran Settings'
                b.setToolTip(title)
                b.setText(b.fontMetrics().elidedText(title,Qt.ElideRight,110))
                b.setToolButtonStyle(Qt.ToolButtonTextUnderIcon)
                b.setIconSize(QSize(41,41))
                name = 'settings'
                if a:
                    key = ((a.get_id() or '')+' '+a.get_executable()+' '+title).lower()
                    name = next((n for pattern,n in APP_MAP if pattern in key),'generic')
                b.setIcon(icon(name))
                b.setFixedSize(118,85)
                b.clicked.connect(lambda checked=False,entry=a:self.start_app(entry))
                grid.addWidget(b,i//5,i%5)
            if not entries:
                grid.addWidget(label('No matching applications','sub'),0,0)
            scroll.setWidget(content)
            self.results = entries
        search.textChanged.connect(populate)
        search.returnPressed.connect(lambda:self.results and self.start_app(self.results[0]))
        populate('')
        self.show()
        search.setFocus()

    def start_app(self,a):
        if a is None:
            self.settings()
        elif not self.session:
            self.run(a.get_display_name())
        else:
            self.dismiss()
            import shlex
            raw = a.get_commandline() or a.get_executable() or ''
            cmd = [tok for tok in shlex.split(raw) if not tok.startswith('%')]
            try:
                if cmd:
                    subprocess.Popen(cmd, start_new_session=True)
                else:
                    a.launch([], None)
            except Exception as e:
                QMessageBox.warning(None,'Unable to start',str(e))

    def tool(self,cmd):
        if cmd == 'nm-connection-editor':
            self.run('xfce4-terminal','-x','nmtui')
        else:
            self.run(*cmd.split())

    def quick(self):
        if RAM:
            self.settings('System')
            return
        layout = self.open('Quick settings',354,340,'right')
        grid = QGridLayout()
        for i,(title,cmd) in enumerate(TOOLS[:4]):
            grid.addWidget(button('  '+title,lambda c=cmd:self.tool(c),['radio','audio','monitor','radio'][i],'',22),i//2,i%2)
        layout.addLayout(grid)
        layout.addWidget(label('Output volume','sub'))
        volume = QSlider(Qt.Horizontal)
        volume.setRange(0,100)
        if self.session:
            vol = output('wpctl','get-volume','@DEFAULT_AUDIO_SINK@').split()
            try:
                volume.setValue(round(float(vol[1])*100))
            except (IndexError,ValueError):
                volume.setEnabled(False)
            volume.sliderReleased.connect(lambda:output('wpctl','set-volume','@DEFAULT_AUDIO_SINK@',str(volume.value())+'%'))
        else:
            volume.setValue(65)
        layout.addWidget(volume)
        row = box()
        row.addWidget(button('  Settings',self.settings,'control'))
        row.addWidget(button('  Lock',lambda:self.run('i3lock','-c','16192b'),'lock'))
        layout.addLayout(row)
        self.show()

    def calendar(self):
        layout = self.open('Calendar',395,360)
        cal = QCalendarWidget()
        cal.setVerticalHeaderFormat(QCalendarWidget.NoVerticalHeader)
        layout.addWidget(cal)
        self.show()

    def power(self):
        layout = self.open('Power',290,228,'right')
        for name,action in [('Lock screen','lock'),('Restart','reboot'),('Shut down','poweroff')]:
            if RAM and action=='lock': continue
            layout.addWidget(button(name,lambda a=action,n=name:self.confirm(a,n)))
        self.show()

    def confirm(self,action,name):
        if action=='lock':
            self.run('i3lock','-c','16192b')
        elif QMessageBox.question(self.popup,name,name+' this computer?',QMessageBox.Yes|QMessageBox.No,QMessageBox.No)==QMessageBox.Yes:
            if RAM: app.exit(20 if action=='poweroff' else 21)
            else: self.run('systemctl',action)

    def change(self,key,value):
        setattr(self,key,value)
        self.save(key,value)
        if key=='clockmode':
            self.tick()
            self.center_clock()
        elif key=='accent':
            self.apply_style()
        else:
            self.make_dock()
            self.place()
            self.popup.raise_()
            if self.popup.width()>380:
                self.timeface.hide()
                self.dateface.hide()

    def set_keyboard(self,layout):
        try:
            apply_keyboard(layout)
        except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as error:
            self.keyboard_error='Layout could not be applied. Try English (US).'
            print('Keyboard configuration failed:',error,file=sys.stderr)
            return
        self.keyboard_error=''
        self.keyboard=layout
        self.save('keyboard',layout)

    def settings(self,page='Desktop'):
        layout = self.open('Settings',762,510)
        layout.setContentsMargins(22,17,22,22)
        body = box(gap=20)
        layout.addLayout(body,1)
        nav = box(vertical=True,gap=5)
        body.addLayout(nav)
        for title,img in [('Desktop','desktop'),('Dock','dock'),('System','control'),('About','info')]:
            b = button('   '+('Appearance' if title=='Desktop' else title),lambda t=title:self.settings(t),img,'nav')
            b.setCheckable(True)
            b.setChecked(title==page)
            b.setFixedWidth(154)
            nav.addWidget(b)
        if RAM and self.session:
            kb = button('   Keyboard',lambda:self.settings('Keyboard'),'editor','nav')
            kb.setCheckable(True)
            kb.setChecked(page=='Keyboard')
            kb.setFixedWidth(154)
            nav.addWidget(kb)
        nav.addStretch()
        identity=box(gap=9)
        identity.addSpacing(6)
        logo=label('')
        logo.setPixmap(icon('mark').pixmap(24,24))
        identity.addWidget(logo)
        identity.addWidget(label('Eran OS  2.0','sub'))
        identity.addStretch()
        nav.addLayout(identity)
        card = frame('card')
        body.addWidget(card,1)
        right = box(card,True,19,9)
        def options(key,values):
            row = box()
            group = QButtonGroup(card)
            for title,val in values:
                b = button(title,lambda v=val:self.change(key,v))
                b.setCheckable(True)
                b.setChecked(getattr(self,key)==val)
                group.addButton(b)
                row.addWidget(b)
            right.addLayout(row)
        if page=='Desktop':
            row = box()
            row.addWidget(label('Wallpaper','heading'))
            row.addStretch()
            row.addWidget(button('Choose image…',self.choose,None,'quietButton'))
            right.addLayout(row)
            row = box(gap=12)
            for title,pic in [('Afterglow',self.default),('Horizon',str(ASSETS/'horizon.png')),('Alpine',str(ASSETS/'alpine.png'))]:
                block = box(vertical=True,gap=5)
                selected = self.wall.filename==pic
                tile = WallpaperTile(pic,title,selected,self.wallpaper)
                tile.setFixedHeight(114 if self.wall.height()>=600 else 88)
                block.addWidget(tile)
                caption = label(('✓  ' if selected else '')+title,'active' if selected else 'sub')
                caption.setAlignment(Qt.AlignCenter)
                block.addWidget(caption)
                row.addLayout(block,1)
            right.addLayout(row)
            right.addStretch()
            line=frame('divider')
            line.setFixedHeight(1)
            right.addWidget(line)
            right.addStretch()
            swatches=box(gap=8)
            swatches.addWidget(label('Accent color','heading'))
            swatches.addStretch()
            group=QButtonGroup(card)
            for title,color in COLORS.items():
                b = button('✓' if self.accent==title else '',lambda t=title:self.ink(t))
                b.setCheckable(True)
                b.setChecked(self.accent==title)
                group.addButton(b)
                b.setAccessibleName(title)
                b.setToolTip(title)
                b.setFixedSize(29,29)
                b.setStyleSheet('QPushButton{background:'+color+';border-radius:14px;padding:0;font-weight:bold;} QPushButton:checked{border:2px solid white;} QPushButton:hover{border:1px solid #c5dff5;}')
                swatches.addWidget(b)
            right.addLayout(swatches)
            right.addStretch()
            line=frame('divider')
            line.setFixedHeight(1)
            right.addWidget(line)
            right.addStretch()
            right.addWidget(label('Desktop clock','heading'))
            options('clockmode',[(mode,mode) for mode in ['12-hour','24-hour','Hidden']])
        elif page=='Keyboard':
            right.addWidget(label('Keyboard layout','heading'))
            def choose_keyboard(code):
                self.set_keyboard(code)
                self.settings('Keyboard')
            for code,title in KEYBOARDS.items():
                item=button(title,lambda c=code:choose_keyboard(c))
                item.setCheckable(True)
                item.setChecked(code==self.keyboard)
                right.addWidget(item)
            right.addWidget(label(self.keyboard_error or 'Use Alt + Shift to switch between English and Hindi.','sub'))
            check=QLineEdit()
            check.setPlaceholderText('Test typing here')
            right.addWidget(check)
            right.addStretch()
        elif page=='Dock':
            right.addWidget(label('Dock position','heading'))
            options('edge',[(k,k) for k in ('Left','Bottom','Right')])
            right.addSpacing(16)
            right.addWidget(label('Icon size','heading'))
            options('size',[('Small',36),('Medium',48),('Large',56)])
            right.addStretch()
            right.addWidget(label('Use Alt + Tab to switch between open windows.','sub'))
        elif page=='System':
            right.addWidget(label('System tools','heading'))
            grid = QGridLayout()
            icons = ['files','archive','monitor','radio','calc','terminal'] if RAM else ['radio','audio','monitor','radio','focus','monitor']
            for i,(name,cmd) in enumerate(TOOLS):
                grid.addWidget(button('  '+name,lambda c=cmd:self.tool(c),icons[i%len(icons)],'',24),i//2,i%2)
            right.addLayout(grid)
            if self.session:
                ip_info = output('ip','-o','-4','addr','show') or 'No IPv4 address'
                dns_info = ''
                if Path('/etc/resolv.conf').exists():
                    dns_info = '  '.join(l.split()[1] for l in Path('/etc/resolv.conf').read_text().splitlines() if l.startswith('nameserver '))
                xr_lines = output('xrandr','--current').splitlines()
                res_info = next((l.strip() for l in xr_lines if '*' in l), 'Framebuffer')
                modes = [l.split()[0] for l in xr_lines if l.startswith('   ') and l.split()]
                for k,v in [('Network',ip_info.replace('\n','  ')),('DNS',dns_info or 'None'),('Display',res_info)]:
                    r_row = box()
                    r_row.addWidget(label(k,'sub'))
                    r_row.addStretch()
                    r_row.addWidget(label(v[:48]))
                    right.addLayout(r_row)
                if len(modes) > 1:
                    m_row = box()
                    m_row.addWidget(label('Resolution','sub'))
                    m_row.addStretch()
                    for m in modes[:4]:
                        m_row.addWidget(button(m, lambda mode=m: (output('xrandr','-s',mode), self.place())))
                    right.addLayout(m_row)
            right.addStretch()
            right.addWidget(button('Power options',self.power))
        else:
            mark = label('')
            mark.setPixmap(icon('eran').pixmap(62,62))
            right.addWidget(mark)
            right.addWidget(label('Eran OS 2.0','title'))
            right.addWidget(label('Afterglow   /   Developer preview','sub'))
            right.addStretch()
            for key,value in [('Kernel',platform.release()),('Architecture',platform.machine()),
                 ('Free storage',f'{shutil.disk_usage("/").free/2**30:.1f} GiB'),
                 ('Session','Installed disk' if os.environ.get('ERAN_INSTALLED')=='1' else 'Eran Desktop' if self.session else 'Windowed preview')]:
                row = box()
                row.addWidget(label(key,'sub'))
                row.addStretch()
                row.addWidget(label(value))
                right.addLayout(row)
        self.show()

    def ink(self,title):
        self.change('accent',title)
        self.settings()

    def choose(self):
        name,_ = QFileDialog.getOpenFileName(self.popup,'Wallpaper',str(Path.home()),'Pictures (*.jpg *.png *.jpeg)')
        self.wallpaper(name)

    def wallpaper(self,name):
        if name and self.wall.set_wall(name):
            self.save('wall',name)
        self.settings()

if __name__=='__main__':
    import signal
    app = QApplication(sys.argv)
    app.setApplicationName('Eran Desktop')
    app.setWindowIcon(icon('eran'))
    app.setStyle('Fusion')
    if "--eran-session" in sys.argv:
        QIcon.setThemeName("Papirus-Dark")
    session = '--eran-session' in sys.argv
    app.setQuitOnLastWindowClosed(not session)
    shell = Shell(session)
    if session:
        pending_sig = []
        signal.signal(signal.SIGUSR1, lambda *_: pending_sig.append('commands'))
        signal.signal(signal.SIGUSR2, lambda *_: pending_sig.append('launcher'))
        sig_poll = QTimer()
        sig_poll.timeout.connect(lambda: pending_sig and getattr(shell, pending_sig.pop(0))())
        sig_poll.start(150)
        rt = os.environ.get('XDG_RUNTIME_DIR')
        if rt:
            try:
                Path(rt, 'eran-shell.pid').write_text(str(os.getpid()))
            except OSError:
                pass
    if RAM:
        QTimer.singleShot(1300,lambda:print('ERAN_EDE',os.getuid(),[a.get_display_name() for a in shell.apps],flush=True))
    sys.exit(app.exec_())
