"""Installer safety checks using synthetic sysfs and procfs, without disk writes."""
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'applications/eran-installer'))
from installer import validate_target

class TestGuards(unittest.TestCase):
    def setUp(self):
        t=TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.base=Path(t.name)
        self.dev=self.base/'vda'
        for p,n in [(self.dev,0),(self.dev/'vda1',1)]:
            (p/'holders').mkdir(parents=True)
            (p/'dev').write_text(f'252:{n}')
        (self.dev/'vda1/partition').write_text('1')
        (self.dev/'size').write_text(str(2**21))
        (self.dev/'ro').write_text('0')
        (self.base/'self').mkdir()
        (self.base/'self/mountinfo').write_text('24 22 252:10 / /other rw')
        (self.base/'swaps').write_text('Filename Type Size Used Priority\n')

    def check(self):
        validate_target('/dev/vda',self.base,self.base)

    def test_free(self):
        self.check()

    def test_busy(self):
        for file,value in [('self/mountinfo','24 22 252:1 / / rw'),
                           ('swaps','Filename\n/dev/vda1 partition'),
                           ('vda/size','1024'),('vda/ro','1')]:
            with self.subTest(file=file):
                path=self.base/file
                original=path.read_text()
                path.write_text(value)
                with self.assertRaises(ValueError): self.check()
                path.write_text(original)
        (self.dev/'vda1/holders/dm-0').touch()
        with self.assertRaises(ValueError): self.check()

    def test_whole_only(self):
        for invalid in ['/dev/vda1','/dev/loop0','/tmp/drive','/dev/nvme0n1p3']:
            with self.assertRaises(ValueError): validate_target(invalid,self.base,self.base)

if __name__ == '__main__':
    unittest.main()
