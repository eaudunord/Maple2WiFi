"""Exercise publisher tooling with ephemeral keys and synthetic images."""
from pathlib import Path
import sys
import json
import hashlib
import os
import tempfile
import unittest
import struct
from unittest.mock import patch
from cryptography.hazmat.primitives.asymmetric import ec
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import loader_feed, publish_release, patch_http
import release_policy as rp


def make_site(root):
    fw,ld=(ec.generate_private_key(ec.SECP256R1()) for _ in range(2))
    fw_id,ld_id=rp.publisher(fw,3),rp.publisher(ld,7)
    for name,key in (('fw',fw),('ld',ld)):
        (root/name).write_bytes(rp.public(key).hex().encode('ascii'))
    f=dict(publisher=fw_id,min="1.0.0",before="2.0.0")
    l=dict(publisher=ld_id,min="1.0.0",before="2.0.0")
    fw_rules=dict(channel=3,protocol=1,accept=[dict(loader=l)])
    ld_rules=dict(channel=7,protocol=1,accept=[dict(firmware=f)])
    loader=root/'stage'
    image=b'M2WMODE1'+bytes(4)+os.urandom(8192)
    meta=loader_feed.publish(image,loader,1,rp.number("1.2.3"),False,ld,policy=ld_rules)
    (root/'loader.lz4').write_bytes((loader/meta['url']).read_bytes())
    (root/'loader.idx').write_bytes((loader/'loader.idx').read_bytes())
    config=dict(version="1.1.0-beta.2",generation=1,rollback=False,tag="demo",dependencies=fw_rules)
    app=bytearray(12288)
    struct.pack_into('<4I',app,0x138,0xffffded3,0x90210142,0x248,0x10000)
    struct.pack_into('<8sII',app,4096,b'M2WPAIR1',rp.number(config['version']),1)
    (root/'application.bin').write_bytes(app)
    uf2=root/'fake.uf2'
    uf2.write_bytes(b'Synthetic test only')
    with patch('device_feed.fw.check_image'),patch('device_feed.ota_service.dual_application',return_value=(app,None)):
        publish_release.publish(config,uf2,loader,root/'site',fw,ld.public_key())
        with unittest.TestCase().assertRaises(ValueError):
            publish_release.publish(dict(config,dependencies=dict(fw_rules,channel=4)),uf2,loader,root/'bad',fw,ld.public_key())
    (root/'device.txt').write_bytes((root/'site/device.txt').read_bytes())
    packages=root/'packages'
    packages.mkdir()
    payload=bytes(64)
    package=struct.pack('<4sIII32s32s48s',b'MRL1',8192,192,0,bytes(32),hashlib.sha256(payload).digest(),b'Test')+payload
    (packages/'example.m2w').write_bytes(package)
    official=rp.publisher(rp.serialization.load_pem_public_key((Path(__file__).resolve().parents[1]/'device-public.pem').read_bytes()))
    rows=[dict(firmware=f,loader=l),dict(firmware=dict(publisher=official,min=5),loader=dict(publisher=official,min=4))]
    policy=dict(protocol=1,version="1.0.0",accept=rows)
    patch_http.export(packages,root/'site',fw,{'example.m2w':policy},root/'sd')
    (root/'patch.bin').write_bytes(next((root/'site/patches').glob('*.bin')).read_bytes())
    assert (root/'sd/00000000.M2W').read_bytes()==(root/'patch.bin').read_bytes()[64:]
    assert json.loads((root/'site/index.json').read_text())[0]['dependencies']==policy


class Tests(unittest.TestCase):
    def test_toolchain(self):
        with tempfile.TemporaryDirectory() as folder:
            make_site(Path(folder))

    def test_versions(self):
        versions=['0.0.0-alpha.0','1.2.3-alpha.84','1.2.3-beta.0','1.2.3-rc.3','1.2.3','1.2.4','127.255.255']
        self.assertEqual(versions,[rp.display(n) for n in sorted(map(rp.number,versions))])
        for invalid in ['01.0.0','0.0','128.0.0','1.256.0','1.0.0-rc.85',True,-1,'1.0.0-snapshot']:
            with self.assertRaises(ValueError):
                rp.number(invalid)

    def test_schema(self):
        r=dict(publisher='1'*32,min="1.0.0")
        row=dict(firmware=r,loader=r)
        for bad in ([],[row,row],[row]*5,[dict(loader=r)],[dict(row,optional=True)],
                    [dict(row,firmware=dict(r,before="1.0.0"))],[dict(row,loader=dict(r,publisher='*'))]):
            with self.assertRaises(ValueError):
                rp.compile_policy(dict(protocol=1,version='1.0.0',accept=bad),'patch')


if __name__=='__main__':
    if len(sys.argv)==3 and sys.argv[1]=='--fixture':
        make_site(Path(sys.argv[2]))
    else:
        unittest.main()
