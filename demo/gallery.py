"""Render the Street Pop gallery through the same Qt icon engine as the shell."""
from pathlib import Path
import os,sys
os.environ.setdefault('QT_QPA_PLATFORM','offscreen')
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'desktop'))
from eran import *
app=QApplication([])
ui=QWidget()
ui.setFixedSize(1340,984)
ui.setStyleSheet('QWidget{background:#0e1123;color:white;font-family:Inter;} QLabel{background:transparent;}')
def item(name,x,y,w,h,size=18,clr='#e5e9ff',bold=False):
    l=QLabel(ui)
    l.setGeometry(x,y,w,h)
    l.setAlignment(Qt.AlignCenter)
    if name.startswith('@'):
        key=name[1:]
        l.setPixmap(icon(key).pixmap(w,h))
        if key=='calendar':
            t=item('30',x,y+int(h*.14),w,h,int(h*.38),'#090915',True)
    else:
        l.setText(name)
        l.setStyleSheet(f'font-size:{size}px;color:{clr};font-weight:{700 if bold else 400};')
    return l
item('@mark',64,42,49,49)
item('Eran OS',126,42,140,49,32,'#ffffff',True)
item('Street Pop',60,108,500,85,73,'white',True).setAlignment(Qt.AlignVCenter)
item('SYSTEM ICONS     /     2.0',970,58,300,27,16,'#afb6cf',True).setAlignment(Qt.AlignRight)
for i,k in enumerate('grid files web photos calendar terminal editor music settings eran focus notes store calc archive pdf monitor radio audio generic'.split()):
    x,y=66+122*(i%10),235+171*(i//10)
    item('@'+k,x+12,y,86,86)
    item('Apps Files Browser Photos Calendar Terminal Editor Music Settings Eran Focus Notes Software Calculator Archive PDF Monitor Wireless Sound Other'.split()[i],x,y+96,110,30,16)
item('Desktop controls',66,581,550,55,26,'white',True).setAlignment(Qt.AlignVCenter)
for i,(k,n) in enumerate(zip(ICONS,'Apps Network Volume Controls Power Desktop Dock About Close Lock Search Focus Notes Switch'.split())):
    x,y=60+174*(i%7),669+(i//7)*131
    item('@'+k,x+54,y,34,34)
    item(n,x,y+48,142,27,16,'#bfc8e7')
ui.show()
app.processEvents()
assert ui.grab().save('Eran-StreetPop.png')
