"""Exercise the author command without a user's signing files."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import struct
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import publish
import release_policy as rp


class Publishing(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.project=self.root/'example'
        self.home=self.root/'private'
        self.project.mkdir()
        self.config=dict(id='garden',name='Garden',description='Homebrew games')
        self.stage=self.project/'stage.bin'
        self.stage.write_bytes(b'M2WMODE1'+bytes(4)+os.urandom(8192))

    def build(self):
        (self.project/'publisher.json').write_text(json.dumps(self.config))
        return publish.build(self.project,home=self.home)

    def loader(self):
        self.config['loader']=dict(file='stage.bin',version='1.2.0',requires=dict(firmware=[
            'maple2wifi/firmware >=5','garden/firmware >=1.1.0 <2.0.0']))

    def test_simple(self):
        patches=self.project/'patches'
        patches.mkdir()
        (patches/'demo.m2w').write_bytes(struct.pack('<4sIII32s32s48s',b'MWP1',8192,137,1,bytes(32),bytes(32),b'Test')+struct.pack('<IIB',12,1,7))
        first=self.build()
        info=publish.read(first/'source.json')
        self.assertEqual(info['provides'],['patches'])
        self.assertEqual(len(info['key']),130)
        self.assertFalse(any(b'PRIVATE KEY' in p.read_bytes() for p in first.rglob('*') if p.is_file()))
        self.config['patches']={'demo.m2w':dict(version='1.1.0',requires=dict(loader=['maple2wifi/loader >=5','garden/loader >=1.2.0']))}
        second=self.build()
        self.assertEqual(publish.read(second/'source.json'),info)
        self.assertEqual(next((second/'patches').glob('*.bin')).read_bytes()[64:72],b'M2WREQ01')
        self.assertEqual(len(publish.read(second/'index.json')[0]['dependencies']['accept']),2)
        (self.home/'garden/publisher.pem').unlink()
        with self.assertRaisesRegex(ValueError,'Restore'):
            self.build()

    def test_paired(self):
        self.loader()
        self.config['firmware']=dict(file='test.uf2',version='1.1.0',requires=dict(loader='garden/loader >=1.2.0 <2.0.0'))
        (self.project/'test.uf2').write_bytes(b'fake')
        app=bytearray(12288)
        struct.pack_into('<8sII',app,4096,b'M2WPAIR1',rp.number('1.1.0'),1)
        with patch('device_feed.fw.check_image'),patch('device_feed.ota_service.dual_application',return_value=(app,None)):
            first,second=self.build(),self.build()
            self.assertEqual((first/'loader/loader.idx').read_bytes(),(second/'loader/loader.idx').read_bytes())
            self.assertEqual((first/'device.txt').read_bytes().splitlines()[0],(second/'device.txt').read_bytes().splitlines()[0])
            self.assertEqual(publish.read(second/'source.json')['provides'],['loader','firmware'])
            self.config["loader"]["version"]="1.2.1"
            self.config["firmware"]["version"]="1.1.1"
            struct.pack_into("<I",app,4104,rp.number("1.1.1"))
            self.build()
            self.config["loader"].update(version="1.2.0",rollback=True)
            self.config["firmware"].update(version="1.1.0",rollback=True)
            struct.pack_into("<I",app,4104,rp.number("1.1.0"))
            restored=self.build()
            self.assertEqual((restored/"device.txt").read_bytes().split()[:4],
                             [b"M2W4",b"3",str(rp.number("1.1.0")).encode(),b"1"])
            self.stage.write_bytes(self.stage.read_bytes()+bytes(4))
            with self.assertRaisesRegex(ValueError,'new version'):
                self.build()

    def test_imported_alias(self):
        self.loader()
        first=self.build()
        imports=self.project/'publishers'
        imports.mkdir()
        (imports/'garden.json').write_bytes((first/'source.json').read_bytes())
        self.config['id']='other'
        self.config['loader']['requires']['firmware']=['garden/firmware >=1.0.0']
        second=self.build()
        metadata=publish.read(second/'loader/manifest.json')
        self.assertEqual(metadata['dependencies']['accept'][0]['firmware']['publisher'],publish.read(first/'loader/manifest.json')['publisher'])
        self.config['loader']['requires']['firmware']=['unknown/firmware >=1.0.0']
        with self.assertRaisesRegex(ValueError,'Unknown publisher'):
            self.build()

    def test_reject_cross_product(self):
        with self.assertRaisesRegex(ValueError,'complete'):
            publish.rules('patch',dict(version="1.0.0",requires={"loader":["a/loader >=5"],"firmware":["a/firmware >=5"]}),{},0)


if __name__=='__main__':
    unittest.main()
