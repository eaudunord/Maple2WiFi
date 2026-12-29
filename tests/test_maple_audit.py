"""Synthetic SH-4 and scheduler fixtures. No disc, emulator or network needed."""
import csv
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from maple_audit import screen
from maple_audit.report import DELAYS, parse, compare, make_row
from maple_audit.catalog import inspect

def program(*ops,addr=0xa05f6c18):
    # PC-relative mov.l @(7,pc),r3, literal at 32
    return struct.pack("<H",0xd307)+struct.pack("<"+"H"*len(ops),*ops).ljust(30,b"\0")+struct.pack("<I",addr)

class Scanner(unittest.TestCase):
    def test_synchronous(self):
        r=screen(program(0xe401,0x2342,0x6232,0x2228,0x8bfc))
        self.assertEqual(r["writes"],["0x4"])
        self.assertEqual(r["loops"][0]["read"],"0x6")
        self.assertIn("possible synchronous submit",r["flags"])

    def test_base_and_displacement(self):
        self.assertEqual(screen(program(0x5236,0x2228,0x8bfc,addr=0xa05f6c00))["reads"],["0x2"])
        self.assertEqual(screen(program(0x7318,0x6232,addr=0x005f6c00))["reads"],["0x4"])

    def test_multiple_reads_and_sr(self):
        # SR load preceding the MOV.L is in the context window.
        b=bytearray(program(0x6232,0x2228,0x8bfc,0x6232,0x4210,0x8bfc))
        b=struct.pack("<HH",0x410e,9)+b
        r=screen(b)
        self.assertEqual(len(r["loops"]),2)
        self.assertIn("review SR",r["flags"])
        self.assertIn("review timeout",r["flags"])

    def test_literal_only_and_clobber(self):
        self.assertFalse(screen(struct.pack("<I",0xa05f6c18))["reads"])
        for op in (0x000b,0xe300,0x420b):
            self.assertFalse(screen(program(op,0x6232,0x2228,0x8bfc))["reads"])
        self.assertFalse(screen(program(0x6232,0x2228,0x8b01))["loops"])
        self.assertIn("unresolved submit",screen(b"\0")["flags"])

    def test_identity(self):
        class Disc:
            boot="GAME.BIN"
            def read(self,*args): return bytes(32768)
            def get(self,name): return b"stock"
        with self.assertRaises(ValueError): inspect(Disc(),bytes(128))

class Timing(unittest.TestCase):
    def setUp(self):
        d=tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.folder=Path(d.name)

    def trace(self,control=False,truncate=False):
        p=self.folder/("game.control.csv" if control else "game.csv")
        with p.open("w",newline="") as f:
            w=csv.writer(f)
            w.writerow("event vblank cycles frames delay_us pc commands pads blocks reads masked read_pc expected_cycles elapsed_cycles".split())
            def event(e,index,tick,delay=0,expected=0,elapsed=0):
                w.writerow([e,index,tick,index,delay,"8c01000c",1,1,0,0,0,0,expected,elapsed])
            event("start",0,0)
            for i,us in enumerate(DELAYS):
                if control: us=0
                tick=3300000*i
                duration=1000+200*us
                event("vb",i,tick,us)
                event("submit",i,tick+1,us,duration)
                event("done",i,tick+1+duration,us,elapsed=duration)
            event("vb",9,29700000)
            if not truncate: event("end",9,29700000)
        return p

    def test_compare(self):
        a=parse(self.trace())
        b=parse(self.trace(True),True)
        self.assertEqual(compare(a,b),[])
        self.assertEqual(a["phases"][7]["max_us"],8005)
        a["phases"][7]["done"]=0
        a["events"]["overlap"]=1
        self.assertIn("stress overlap",compare(a,b))
        self.assertTrue(any("8000" in x for x in compare(a,b)))

    def test_incomplete_or_swapped(self):
        with self.assertRaises(ValueError): parse(self.trace(truncate=True))
        with self.assertRaises(ValueError): parse(self.trace(True))
        (self.folder/"game.capture.json").write_text(json.dumps({"complete":False}))
        self.assertIn("incomplete",make_row({"modules":{}},self.folder,"game")["flags"][0])

if __name__=="__main__":
    unittest.main()
