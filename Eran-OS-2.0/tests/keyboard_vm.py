"""Verify XKB group switching with real keystrokes in a diskless VM."""
import time
from pathlib import Path
import ui_vm as ui


def main():
    ui.OUT = Path('build/keyboard')
    ui.OUT.mkdir(exist_ok=True, parents=True)
    ui.LOG = ui.OUT / 'serial.log'
    vm = ui.VM()
    try:
        vm.wait()
        vm.launch('keyboard')
        x, y = ui.expect(vm, 'keyboard', 'settings')
        vm.click(x+111, y+137)
        ui.expect(vm, 'selected')
        vm.click(x+110, y+210)
        vm.key('alt-shift')
        time.sleep(1)
        vm.key('k', 'l', 'm')
        ui.expect(vm, 'hindi')
        vm.key('alt-shift')
        time.sleep(1)
        vm.key('spc', 'k', 'l', 'm')
        ui.expect(vm, 'bilingual')
    finally:
        vm.close()


if __name__ == '__main__':
    main()
