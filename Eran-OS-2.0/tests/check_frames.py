"""Recheck a captured run against UI reference fragments."""
from ui_vm import ROOT, locate
from PIL import Image


def check(folder, name, marker, visible):
    with Image.open(ROOT/'build'/folder/(name+'.png')) as frame:
        found = locate(frame.convert('RGB'), marker)
        if bool(found) != visible:
            raise AssertionError((name,marker,visible))
        print('PASS', folder, name, marker, 'visible' if visible else 'absent')


if __name__=='__main__':
    for name in 'calc result device pci photos zoom updater repair assistant storage install editor keyboard'.split():
        check('ui',name,name,True)
    for before,after in [('calc','result'),('device','pci'),('photos','zoom'),
                         ('updater','repair'),('assistant','storage')]:
        check('ui',before,after,False)
    for name,marker in [('switch','result'),('back','device'),('rescan','install')]:
        check('ui',name,marker,True)
    for name in ('selected','hindi','bilingual'):
        check('keyboard',name,name,True)
        check('keyboard','settings',name,False)
