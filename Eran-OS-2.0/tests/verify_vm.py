#!/usr/bin/python3
"""End-to-end QEMU verification: network/DNS, virtual disk installation, and installed disk UEFI boot."""
import os
import re
import tempfile
import shutil
import select
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'
ISO = ROOT / 'dist/Eran-OS-2.0-Afterglow-amd64.iso'
OFFLINE = '--offline' in sys.argv
NIC = 'none' if OFFLINE else 'user,model=virtio-net-pci'
OVMF_CODE = '/usr/share/OVMF/OVMF_CODE_4M.fd'
OVMF_VARS = '/usr/share/OVMF/OVMF_VARS_4M.fd'


class Serial:
    def __init__(self,path):
        for suffix in ('.in','.out'):
            os.mkfifo(str(path)+suffix,0o600)
        self.tx=os.open(str(path)+'.in',os.O_RDWR)
        self.rx=os.open(str(path)+'.out',os.O_RDWR)

    def sendall(self,data):
        if os.write(self.tx,data)!=len(data):
            raise IOError('Incomplete serial write')

    def close(self):
        if self.tx is not None:
            os.close(self.tx)
            os.close(self.rx)
            self.tx=None


def spawn(args, serial=False):
    # Only private pipes are needed. No listening sockets.
    port = DISK.parent/'console'
    if any(OVMF_CODE in arg for arg in args):
        shutil.copyfile(OVMF_VARS, DISK.parent/'vars.fd')
    ser = Serial(port) if serial else None
    if serial: args.extend(['-serial',f'pipe:{port}'])
    vm = subprocess.Popen(args+['-monitor','stdio'],stdin=subprocess.PIPE,bufsize=0,
                          stdout=subprocess.DEVNULL,cwd=ROOT)
    if ser: ser.proc=vm
    return vm,vm.stdin,ser


def monitor_send(mon, *cmds, delay=0.16):
    for c in cmds:
        mon.write((c + '\n').encode())
        mon.flush()
        time.sleep(delay)


def read_until(ser, log_file, needle, timeout=90):
    buf = ''
    deadline = time.monotonic() + 3*timeout
    while time.monotonic() < deadline:
        if ser.proc.poll() is not None: raise RuntimeError("VM exited before "+needle)
        if select.select([ser.rx],[],[],.5)[0]:
            chunk = os.read(ser.rx,4096)
            if not chunk:
                break
            text = chunk.decode('utf-8', 'replace')
            log_file.write(text)
            log_file.flush()
            buf += text
            if needle in buf:
                return buf
    raise TimeoutError(f'Timed out waiting for {needle!r}; tail:\n{buf[-1000:]}')


def run_install_test():
    subprocess.run(['qemu-img', 'create', '-f', 'qcow2', str(DISK), '1G'], check=True)

    proc, mon_sock, ser = spawn([
        'qemu-system-x86_64', '-accel', 'tcg', '-cpu', 'Nehalem', '-m', '1536', '-smp', '2',
        '-vga', 'std', '-display', 'none', '-no-reboot',
        '-nic', NIC,
        '-boot', 'd', '-cdrom', str(ISO),
        '-drive', f'file={DISK},if=virtio,format=qcow2',
        '-drive', f'if=pflash,format=raw,readonly=on,file={OVMF_CODE}',
        '-drive', f'if=pflash,format=raw,file={DISK.parent}/vars.fd',
    ],serial=True)
    try:
        with open(BUILD / 'install-vm.log', 'w') as log_f:
            read_until(ser, log_f, 'GNU GRUB', timeout=45)
            time.sleep(0.5)
            # Entry 2: Hardware diagnostics / serial console
            monitor_send(mon_sock, 'sendkey down', 'sendkey down', 'sendkey ret')
            read_until(ser, log_f, 'Eran recovery console', timeout=60)
            time.sleep(2.5)

            if not OFFLINE:
                ser.sendall(b'ip -o -4 addr show\ncat /etc/resolv.conf\n')
                ser.sendall(b'python3 -c "import socket;print(\'DNS_TEST:\',socket.gethostbyname(\'archive.ubuntu.com\'))"\n')
                ser.sendall(b'echo NET_""DONE\n')
                net = read_until(ser,log_f,'NET_DONE',timeout=25)
                assert 'eth0    inet ' in net and 'nameserver ' in net and re.search(r'DNS_TEST: [0-9]+\.',net), net
            else:
                print('SKIP: networking (--offline)',flush=True)

            ser.sendall(b'eran-installer --auto --disk /dev/vda --user satyam --hostname eran-vm\n')
            read_until(ser, log_f, 'ERAN_INSTALL_COMPLETE', timeout=120)
            time.sleep(0.5)
            ser.sendall(b'\npoweroff -f\n')
            time.sleep(3)
            try:
                monitor_send(mon_sock, 'quit')
            except OSError:
                pass
        ser.close()
        proc.wait(timeout=20)
    finally:
        mon_sock.close()
        if ser: ser.close()
        if proc.poll() is None:
            proc.kill()
            proc.wait()
    print('PASS: Live ISO virtual disk installation succeeded')


def populated_manager(path):
    # The old size check passed on the empty frame before Qt finished painting.
    # Require the Task Manager danger button, metric cards and populated grid.
    from PIL import Image
    with Image.open(path) as image:
        im=image.convert('RGB')
        colors={rgb:n for n,rgb in im.getcolors(im.width*im.height)}
        if colors.get((184,58,75),0)<500 or colors.get((29,33,56),0)<8000:
            return False
        rows = im.tobytes()
        lines = [y for y in range(im.height) if bytes((39,44,71))*200 in
                 rows[y*im.width*3:(y+1)*im.width*3]]
        if len(lines)<4:
            return False
        table=im.crop((0,lines[0],im.width,lines[-1]))
        return table.tobytes().count(bytes((245,246,255)))>50


def run_installed_boot_test():
    log_path = BUILD / 'installed-vm.log'
    shot_path = BUILD / 'test-installed-disk.png'
    for p in (log_path, shot_path):
        if p.exists():
            p.unlink()

    proc, mon_sock, ser = spawn([
        'qemu-system-x86_64', '-accel', 'tcg', '-cpu', 'Nehalem', '-m', '1536', '-smp', '2',
        '-vga', 'std', '-display', 'none', '-no-reboot',
        '-nic', NIC,
        '-drive', f'file={DISK},if=virtio,format=qcow2',
        '-drive', f'if=pflash,format=raw,readonly=on,file={OVMF_CODE}',
        '-drive', f'if=pflash,format=raw,file={DISK.parent}/vars.fd',
        '-serial', f'file:{log_path}',
    ])

    try:
        deadline = time.monotonic() + 260
        while time.monotonic() < deadline:
            if log_path.exists():
                txt = log_path.read_text(errors='replace')
                if 'ERAN_INSTALLED' in txt and 'ERAN_EDE' in txt:
                    break
            time.sleep(1)
        else:
            tail = log_path.read_text(errors='replace')[-1500:] if log_path.exists() else ''
            raise TimeoutError(f'Installed OS did not reach ERAN_EDE:\n{tail}')

        time.sleep(2)
        # Write a persistent file on ext4 Desktop via Terminal (Ctrl+Alt+T)
        monitor_send(mon_sock, 'sendkey ctrl-alt-t')
        time.sleep(12)
        keys = [
            'sendkey ' + {'D': 'shift-d', '/': 'slash', '.': 'dot', '>': 'shift-dot', '&': 'shift-7', ' ': 'spc'}.get(ch, ch)
            for ch in 'echo ok>Desktop/persist.txt&&sync'
        ] + ['sendkey ret']
        monitor_send(mon_sock, *keys)
        time.sleep(2)
        monitor_send(mon_sock, 'sendkey alt-f4')
        time.sleep(1)

        monitor_send(mon_sock, 'sendkey meta_l-spc')
        time.sleep(2.5)
        monitor_send(mon_sock, 'sendkey t', 'sendkey a', 'sendkey s', 'sendkey k', 'sendkey ret')
        deadline = time.monotonic()+75
        while time.monotonic()<deadline:
            monitor_send(mon_sock,f'screendump {shot_path.relative_to(ROOT)} -f png')
            time.sleep(1.5)
            try:
                if populated_manager(shot_path):
                    print('PASS: Task Manager metrics and process grid rendered',flush=True)
                    break
            except OSError:
                continue  # QEMU may still be encoding the screenshot.
        else:
            raise AssertionError('Task Manager grid did not render')
        monitor_send(mon_sock,'quit')
        proc.wait(timeout=20)
    finally:
        mon_sock.close()
        if ser: ser.close()
        if proc.poll() is None:
            proc.kill()
            proc.wait()

    assert shot_path.exists() and shot_path.stat().st_size > 10000
    print('PASS: Installed virtual disk UEFI boot reached ERAN_INSTALLED & ERAN_EDE')


def run_installed_bios_boot_test():
    log_path = BUILD / 'installed-bios-vm.log'
    for p in (log_path,):
        if p.exists():
            p.unlink()

    proc, mon_sock, ser = spawn([
        'qemu-system-x86_64', '-accel', 'tcg', '-cpu', 'Nehalem', '-m', '1536', '-smp', '2',
        '-vga', 'std', '-display', 'none', '-no-reboot','-nic','none',
        '-drive', f'file={DISK},if=virtio,format=qcow2',
        '-serial', f'file:{log_path}',
    ])
    try:
        deadline = time.monotonic() + 260
        txt = ''
        while time.monotonic() < deadline:
            if log_path.exists():
                txt = log_path.read_text(errors='replace')
                if 'ERAN_INSTALLED' in txt and 'ERAN_EDE' in txt:
                    break
            time.sleep(1)
        else:
            tail = txt[-1500:]
            raise TimeoutError(f'Installed disk BIOS boot did not reach ERAN_EDE:\n{tail}')
        assert 'ERAN_HOME_FILES persist.txt' in txt, f'Persistence file missing on reboot:\n{txt[-1000:]}'
        monitor_send(mon_sock, 'quit')
        proc.wait(timeout=20)
    finally:
        mon_sock.close()
        if ser: ser.close()
        if proc.poll() is None:
            proc.kill()
            proc.wait()
    print('PASS: Installed virtual disk Legacy BIOS boot + ext4 cross-reboot persistence verified')


def run_bios_boot_test():
    log_path = BUILD / 'bios-vm.log'
    for p in (log_path,):
        if p.exists():
            p.unlink()

    proc, mon_sock, ser = spawn([
        'qemu-system-x86_64', '-accel', 'tcg', '-cpu', 'Nehalem', '-m', '1536', '-smp', '2',
        '-vga', 'std', '-display', 'none', '-no-reboot',
        '-boot', 'd', '-cdrom', str(ISO),
        '-serial', f'file:{log_path}',
    ])
    try:
        deadline = time.monotonic() + 260
        while time.monotonic() < deadline:
            if log_path.exists():
                txt = log_path.read_text(errors='replace')
                if 'ERAN_INIT' in txt and 'ERAN_EDE' in txt:
                    break
            time.sleep(1)
        else:
            tail = log_path.read_text(errors='replace')[-1500:] if log_path.exists() else ''
            raise TimeoutError(f'BIOS live ISO did not reach ERAN_EDE:\n{tail}')
        monitor_send(mon_sock, 'quit')
        proc.wait(timeout=20)
    finally:
        mon_sock.close()
        if ser: ser.close()
        if proc.poll() is None:
            proc.kill()
            proc.wait()
    print('PASS: Live ISO BIOS boot reached ERAN_INIT & ERAN_EDE')


if __name__ == '__main__':
    BUILD.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=BUILD) as tmp:
        DISK=Path(tmp)/'disk.qcow2'
        run_install_test()
        run_installed_boot_test()
        run_installed_bios_boot_test()
        run_bios_boot_test()
