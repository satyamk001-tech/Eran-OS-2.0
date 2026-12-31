"""Diskless BIOS live image tests over QMP stdio. No host disks or network."""
import json, subprocess, time, os, select
from pathlib import Path
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
os.chdir(ROOT)
OUT=Path('build/ui')
OUT.mkdir(parents=True,exist_ok=True)
LOG=OUT/'serial.log'

class VM:
    def __init__(self):
        self.proc=subprocess.Popen(['qemu-system-x86_64','-accel','tcg','-cpu','Nehalem',
            '-m','1536','-smp','2','-display','none','-nic','none','-vga','std',
            '-boot','d','-cdrom','dist/Eran-OS-2.0-Afterglow-amd64.iso',
            '-usb','-device','usb-tablet','-serial',f'file:{LOG}','-qmp','stdio'],
            stdin=subprocess.PIPE,stdout=subprocess.PIPE,bufsize=0)
        self.recv()
        self.call('qmp_capabilities')

    def recv(self):
        if not select.select([self.proc.stdout],[],[],30)[0]:
            raise TimeoutError('No QMP reply')
        return json.loads(self.proc.stdout.readline())

    def call(self,cmd,**args):
        self.proc.stdin.write((json.dumps(dict(execute=cmd,arguments=args))+'\n').encode())
        while True:
            reply=self.recv()
            if 'error' in reply: raise RuntimeError(reply)
            if 'return' in reply: return reply['return']

    def wait(self):
        for _ in range(240):
            if 'ERAN_EDE 1000' in LOG.read_text(errors='replace'):
                time.sleep(2)
                print('Desktop ready',flush=True)
                return
            time.sleep(1)
        raise TimeoutError(LOG.read_text(errors='replace')[-900:])

    def key(self,*keys):
        for name in keys:
            parts=name.split('-')
            evs=[dict(type='key',data=dict(down=True,key=dict(type='qcode',data=k))) for k in parts]
            evs+=[dict(type='key',data=dict(down=False,key=dict(type='qcode',data=k))) for k in reversed(parts)]
            self.call('input-send-event',events=evs)
            time.sleep(.18)

    def click(self,x,y):
        self.call('input-send-event',events=[dict(type='abs',data=dict(axis=a,value=round(v*32767/n)))
            for a,v,n in [('x',x,1023),('y',y,767)]])
        time.sleep(.25)
        for down in [True,False]:
            self.call('input-send-event',events=[dict(type='btn',data=dict(button='left',down=down))])
            time.sleep(.2)

    def snap(self,name):
        path=OUT/(name+'.png')
        path.unlink(missing_ok=True)
        self.call('screendump',filename=str(path),format='png')
        for _ in range(40):
            try:
                with Image.open(path) as im: return im.convert('RGB')
            except (FileNotFoundError,SyntaxError,EOFError,OSError):
                time.sleep(.05)
        with Image.open(path) as im: return im.convert('RGB')

    def launch(self,query):
        self.key('meta_l-spc')
        time.sleep(2.2)
        self.key(*query,'ret')

    def close(self):
        self.proc.terminate()
        self.proc.wait(timeout=15)

def locate(frame,name):
    """Match a reviewed, static text region anywhere on the guest display."""
    with Image.open(ROOT/'tests/markers'/(name+'.png')) as ref:
        w,h=ref.size
        rows=[ref.crop((0,y,w,y+1)).tobytes() for y in range(h)]
        y=max(range(h),key=lambda n:len(set(rows[n])))
        pixels=frame.tobytes()
        pos=pixels.find(rows[y])
        while pos>=0:
            top,x=divmod(pos//3,frame.width)
            top-=y
            if pos%3==0 and frame.crop((x,top,x+w,top+h)).tobytes()==ref.tobytes():
                return x,top
            pos=pixels.find(rows[y],pos+1)

def expect(vm,marker,shot=None,timeout=45):
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        frame=vm.snap('latest')
        pos=locate(frame,marker)
        if pos:
            frame.save(OUT/((shot or marker)+'.png'))
            print('PASS',shot or marker,pos,flush=True)
            return pos
        time.sleep(1)
    raise AssertionError(f'No {marker} on screen. See {OUT}/latest.png and {LOG}')

def run(vm):
    vm.wait()
    vm.launch('calc')
    x,y=expect(vm,'calc')
    for dx,dy in [(23,305),(273,306),(193,357),(273,467)]:
        vm.click(x+dx,y+dy)
    expect(vm,'result')
    vm.launch('device')
    expect(vm,'device')
    vm.key('alt-tab')
    expect(vm,'result','switch')
    vm.key('alt-tab')
    x,y=expect(vm,'device','back')
    vm.click(x+59,y+120)
    expect(vm,'pci')
    for _ in range(2):
        vm.key('alt-f4')
        time.sleep(1.5)
    vm.launch('photos')
    x,y=expect(vm,'photos')
    time.sleep(1)
    vm.click(x+360,y+46)
    time.sleep(3)
    expect(vm,'zoom')
    vm.key('alt-f4')
    time.sleep(2.5)
    vm.launch('updater')
    x,y=expect(vm,'updater')
    time.sleep(1)
    vm.click(x+275,y+82)
    time.sleep(2)
    expect(vm,'repair')
    vm.key('alt-f4')
    time.sleep(2.5)
    vm.launch('assistant')
    x,y=expect(vm,'assistant')
    vm.click(x+373,y+79)
    expect(vm,'storage')
    vm.key('alt-f4')
    time.sleep(2.5)
    vm.launch('install')
    x,y=expect(vm,'install')
    vm.click(x+475,y+12)
    time.sleep(1)
    expect(vm,'install','rescan')
    vm.key('alt-f4')
    time.sleep(2.5)
    vm.launch('editor')
    time.sleep(12)
    vm.key(*'afterglow')
    time.sleep(1)
    expect(vm,'editor')
    vm.key('ctrl-z','alt-f4')
    time.sleep(2.0)
    vm.launch('keyboard')
    time.sleep(3)
    expect(vm,'keyboard')

if __name__=='__main__':
    vm=VM()
    try:
        run(vm)
    finally:
        vm.close()
