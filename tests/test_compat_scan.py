"""Synthetic fixtures. No game files or SDK needed."""
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import compat_scan as sc


class Survey(unittest.TestCase):
    def setUp(self):
        self.sig={k:bytes([i+1])*16+bytes([0x80+i])*(n-16)
                  for i,(k,(_,n)) in enumerate(sc.ANCHORS.items())}
        self.b=bytearray(15000)
        for name,off in zip(self.sig,(0,200,400,8000,10000)):
            self.b[off:off+len(self.sig[name])]=self.sig[name]
        self.base=0x8c010000
        struct.pack_into("<III",self.b,600,self.base,self.base+200,self.base+400)
        for i in (-6856,-6248,-5996):
            struct.pack_into("<I",self.b,8000+i,self.base+8000)

    def result(self):
        return sc.analyze(self.b,self.sig)

    def test_stages(self):
        self.assertEqual(self.result()["result"],"Full signature")
        self.assertEqual(self.result()["layout"],"Q3/AFO")
        self.b[10050]=0
        self.assertEqual(self.result()["result"],"Storage review")
        self.b[8050]=0
        self.assertEqual(self.result()["result"],"DTE only")
        self.b[30]=0
        self.assertEqual(self.result()["result"],"Partial")
        self.assertEqual(sc.analyze(bytes(400),self.sig)["result"],"No DTE match")

    def test_ambiguity(self):
        self.b[9000:9110]=self.b[:110]
        self.assertFalse(self.result()["tables"])
        self.assertEqual(self.result()["result"],"Partial")

    def test_bad_pointer(self):
        self.b[600]=1
        self.assertEqual(self.result()["result"],"DTE only")

    def test_input_checks(self):
        with self.assertRaises(ValueError):
            sc.signatures(self.b)
        with tempfile.TemporaryDirectory() as d:
            gdi=Path(d)/"test.gdi"
            gdi.write_text('1\n3 45000 4 2352 "../outside.bin" 0\n')
            with self.assertRaises(ValueError):
                sc.Disc(gdi)
            patch=Path(d)/"test.dcp"
            with zipfile.ZipFile(patch,"w") as z:
                z.writestr("SUB/DEMO.BIN.xdelta",b"")
                z.writestr("bootsector/IP.BIN",b"")
            self.assertEqual([x for x in sc.members(patch) if sc.executable(x)],["SUB/DEMO.BIN"])

    def test_cache_and_report(self):
        with tempfile.TemporaryDirectory() as d:
            f=Path(d)/"game.bin"
            f.write_bytes(self.b)
            cache={}
            job=dict(title="<demo>",source=str(f))
            original=list(sc.scan(job,self.sig,cache))
            self.assertEqual(original,list(sc.scan(job,self.sig,cache)))
            f.write_bytes(b"modified")
            changed=list(sc.scan(job,self.sig,cache))
            self.assertNotEqual(original,changed)
            sc.output(changed,Path(d))
            self.assertEqual(json.loads((Path(d)/"results.json").read_text()),changed)
            self.assertIn("&lt;demo&gt;",(Path(d)/"index.html").read_text(encoding="utf-8"))


if __name__=="__main__":
    unittest.main()
