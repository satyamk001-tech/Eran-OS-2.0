"""Build a freedesktop icon theme from the Eran Street Pop SVG masters."""
from pathlib import Path
import shutil,sys
base=Path(__file__).resolve().parent
theme=Path(sys.argv[1])/'Eran-StreetPop'
apps=theme/'scalable/apps'
apps.mkdir(parents=True,exist_ok=True)
(theme/'index.theme').write_text("""[Icon Theme]
Name=Eran Street Pop
Comment=Afterglow application icons
Inherits=Papirus-Dark,Adwaita,hicolor
Directories=scalable/apps

[scalable/apps]
Size=64
MinSize=12
MaxSize=512
Type=Scalable
Context=Applications
""")
aliases={
'grid':'view-app-grid xfce4-appfinder system-run','files':'Thunar thunar org.xfce.thunar system-file-manager org.gnome.Nautilus',
'web':'firefox firefox-esr chromium web-browser org.mozilla.firefox','photos':'ristretto org.xfce.ristretto org.gnome.Loupe',
'calendar':'org.gnome.Calendar x-office-calendar','terminal':'xfce4-terminal org.xfce.terminal utilities-terminal org.gnome.Terminal',
'editor':'mousepad org.xfce.mousepad org.gnome.TextEditor accessories-text-editor','music':'vlc org.videolan.VLC multimedia-player',
'settings':'org.gnome.Settings xfce4-settings-manager preferences-system','notes':'xfce4-notes accessories-notes',
'calc':'qalculate-gtk qalculate org.gnome.Calculator accessories-calculator','archive':'file-roller org.gnome.FileRoller',
'pdf':'evince org.gnome.Evince','store':'synaptic org.gnome.Software system-software-install',
'monitor':'xfce4-taskmanager utilities-system-monitor org.gnome.SystemMonitor',
'radio':'nm-connection-editor preferences-system-network','audio':'pavucontrol multimedia-volume-control',
'focus':'org.gnome.clocks','eran':'eran-desktop','generic':'application-x-executable'}
for name,ids in aliases.items():
    for alias in ['eran-'+name]+ids.split():
        shutil.copyfile(base/'desktop/assets'/(name+'.svg'),apps/(alias+'.svg'))
