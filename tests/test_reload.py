"""Offline tests for the experimental resident. Set M2W_TEST_GDI for local disc checks."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"game"/"runtime"))
import reload as r
from reload_modem import launcher_probes, modem_sites, render_modem, reset_pair, slot_literals


class Disc:
    boot = "1ST_READ.BIN"
    def __init__(self):
        self.data = {self.boot:bytes(4096), "WEB.BIN":b"W"*4096}
        for name, data in self.data.items():
            self.data[name] = data[:44]+struct.pack("<I",r.APP+256)+data[48:]
        self.files = {k:(0,len(v)) for k,v in self.data.items()}

    def read(self, sector, length):
        assert (sector,length)==(45000,32768)
        return b"SEGA SEGAKATANA ".ljust(length,b"\0")

    def get(self, name):
        return self.data[name]


class Reload(unittest.TestCase):
    def setUp(self):
        self.disc = Disc()
        self.game = self.disc.get(self.disc.boot)
        self.web = self.disc.get("WEB.BIN")

    def build(self, changes):
        # Exercise package policy independently of proprietary library code.
        def adapter(*_):
            return {128:"low_jump"}, [(0,48),(64,80)], ["low-jump"], 0
        with patch.object(r,"katana",return_value=True), patch.object(r,"launcher_sites",adapter):
            return r.plan(self.disc, changes)

    def test_uncovered_slot_access_blocks_modem_build(self):
        # Real SH-4 MOV.L @(disp,PC),Rn referring to a G2 literal. Test a
        # secondary without a DTE table and the primary before any handoff.
        for name in self.disc.data:
            for addr in (0xa0600004,0x80600000,0xa0600480,0xa0600404):
                with self.subTest(module=name,addr=addr):
                    b=bytearray(self.disc.data[name])
                    struct.pack_into("<HHI",b,512,0xd100,9,addr)
                    with patch.dict(self.disc.data,{name:bytes(b)}), patch.object(r,"katana",return_value=True):
                        with self.assertRaisesRegex(ValueError,"Uncovered modem access in "+name):
                            r.plan(self.disc,{},True)

    def test_unknown_is_inert(self):
        self.assertFalse(r.katana(self.game))
        fix={44:"test"}
        self.assertIsNone(modem_sites(self.game,fix))
        self.assertEqual(fix,{44:"test"})
        self.assertEqual(r.launcher_sites(self.game,True,True),({},[(0,48)],[],0))
        with self.assertRaises(ValueError):
            r.plan(self.disc,{},True)

    def test_embedded_requires_complete_copy_and_unique_reference(self):
        # Synthetic image with no retail launcher bytes.
        start = 512
        image = bytearray(self.game.ljust(start+14856,bytes(1)))
        struct.pack_into("<I", image, start+0x428, 0x8c00e004)
        struct.pack_into("<I", image, 256, r.APP+start)
        with patch.object(r,"EMBEDDED_SHA",r.sha(image[start:])), patch.object(r,"users",return_value=[54]):
            fix, regions, kinds, _ = r.launcher_sites(image,False,False)
            self.assertEqual(kinds,["embedded"])
            self.assertEqual(fix[start+0x368],"arrive")
            self.assertIn((start,len(image)),regions)
            image[-1] ^= 1
            self.assertEqual(r.launcher_sites(image,False,False)[0],{})
            image[-1] ^= 1
            struct.pack_into("<I",image,260,r.APP+start)
            with self.assertRaisesRegex(ValueError,"embedded launcher reference"):
                r.launcher_sites(image,False,False)

    def test_runs(self):
        new=b"012ab5c7d"
        self.assertEqual(list(r.spans(b"012345678",new)),[(3,b"ab"),(6,b"c"),(8,b"d")])
        edits=self.web[:100]+b"XWY"+self.web[103:-1]+b"Z"
        m=self.build({"WEB.BIN":edits})
        self.assertEqual([s["offset"] for s in m["rows"][1]["sites"]],[100,102,128,4095])
        self.assertEqual(m["rows"][1]["edited_sha256"],hashlib.sha256(edits).hexdigest())

    def test_protected_and_invalid(self):
        for pos in [0,44,47,64,79,128,131]:
            with self.subTest(pos=pos), self.assertRaises(ValueError):
                self.build({"WEB.BIN":self.web[:pos]+b"A"+self.web[pos+1:]})
        for changes in [{},{"ASSET.PVR":self.web},{"WEB.BIN":self.web},
                        {"WEB.BIN":self.web[:-1]},{"WEB.BIN":self.web+b"X"}]:
            with self.assertRaises(ValueError):
                self.build(changes)

    def test_indistinguishable_copies(self):
        self.disc.data["WEB.BIN"]=self.game
        with self.assertRaisesRegex(ValueError,"Identical"):
            self.build({"WEB.BIN":self.game[:-1]+b"X"})

    def test_context_conflict(self):
        with self.assertRaisesRegex(ValueError,"Conflicting"):
            render_modem([{"network":{"dk":{"STATUS":x}}} for x in [1,2]])

    @unittest.skipUnless(shutil.which("sh-elf-gcc"),"optional SH toolchain")
    def test_package(self):
        m=self.build({"WEB.BIN":self.web[:-1]+b"X"})
        blob=r.compile_plan(m,"Offline test")
        r.verify_plan(self.disc,m)
        self.assertNotEqual(m["rows"][1]["bound_sha256"],m["rows"][1]["edited_sha256"])
        m["rows"][1]["sites"][0]["before"]="00"
        with self.assertRaisesRegex(ValueError,"preimage"):
            r.verify_plan(self.disc,m)
        self.assertEqual(blob[:4],b"MRL1")
        self.assertEqual(blob[48:80],hashlib.sha256(blob[128:]).digest())
        self.assertEqual(blob[16:48].hex(),m["source"])
        self.assertLessEqual(len(blob)-128,m["span"])
        self.assertLessEqual(m["span"],16384)

    @unittest.skipUnless(os.environ.get("M2W_TEST_GDI"),"optional local GDI")
    def test_local_candidates(self):
        d=r.Disc(Path(os.environ["M2W_TEST_GDI"]))
        m=r.plan(d,{},True,True)
        if m["source"].startswith("4998d5e3"):
            self.assertEqual(m["loaders"],[0x0c2470a3])
            web=d.get("2_DP.BIN")
            self.assertEqual(r.browser_exit_site(web),0x57a4c)
            plan=r.plan(d,{},True,True,True)
            self.assertEqual([(row["name"],s["offset"]) for row in plan["rows"]
                              for s in row["sites"] if s["value"]=="exit_vector"],
                             [("2_DP.BIN",0x57a4c)])
            changed=bytearray(web)
            changed[0x579ee]^=1
            with self.assertRaises((ValueError,IndexError,struct.error)):
                r.browser_exit_site(bytes(changed))
        for name,(_,size) in d.files.items():
            if size!=14856:
                continue
            low=d.get(name)
            if r.crc(low) not in m["loaders"]:
                continue
            self.assertTrue(reset_pair(low,0x704))
            self.assertEqual(slot_literals(low),{0x704,0x708})
            altered=bytearray(low)
            altered[0x708]^=1
            self.assertFalse(reset_pair(altered,0x704))
            if r.crc(low)==0x0c2470a3:
                self.assertEqual(r.crc(low[0x36c:0x704]),0x7c88fb74)
                self.assertEqual(r.crc(low[0x70c:0x1544]),0x0fc8e2d5)
        expected={
            "df595930":{"1ST_READ.BIN"},
            "e2972c01":{"1ST_READ.BIN","QUAKE3/INTRO.BIN"},
            "10ba0712":{"1ST_READ.BIN"},
            "15e2b234":{"BBA/FM_UTL.BIN","BBA/FM_UTL_PPPOE.BIN"},
        }.get(m["source"][:8])
        if expected:
            self.assertEqual(expected,{row["name"] for row in m["rows"]
                if "standalone modem probe" in row["kinds"]})
        if m["source"].startswith("10ba071256df1581"):
            with self.assertRaisesRegex(ValueError, "ut-bba"):
                r.compile_plan(m,"Wrong transport")
            if shutil.which("sh-elf-gcc"):
                lan,blob=r.ut_package(Path(os.environ["M2W_TEST_GDI"]))
                self.assertEqual(blob[16:48].hex(),m["source"])
                self.assertEqual(blob[48:80],hashlib.sha256(blob[128:]).digest())
                self.assertEqual(r.BASE+struct.unpack_from("<I",blob,12)[0],lan["entry"])
                self.assertIn("_lan_open",lan["symbols"])
                self.assertNotIn("_dte_open",lan["symbols"])
            for events in (False, True):
                rows = r.plan(d, {}, True, events)["rows"]
                boot = rows[0]
                self.assertIn("UT RGB", boot["kinds"])
                self.assertIn("standalone modem probe", boot["kinds"])
                cable = [s for s in boot["sites"] if s["offset"] == 0xb8]
                self.assertEqual(cable, [dict(offset=0xb8, before="03881189",
                                              value=0x8b11c802, edit=False)])
                self.assertFalse(any("UT RGB" in row["kinds"] for row in rows[1:]))
        rows={row["name"]:row for row in m["rows"]}
        def edits(name):
            return {site["offset"]:site["value"] for site in rows[name]["sites"]}
        key=m["source"][:8]
        if key=="e90c370b":
            self.assertEqual(edits("WSB2K2.BIN")[0xb5fa0],"wsb_menu")
            self.assertEqual(edits("WSB2K2.BIN")[0xb1e40],"wsb_keyboard")
        if key=="169f6920":
            self.assertEqual(edits(d.boot)[0x1368e0],"after_read")
            self.assertNotIn(0x1368ec,edits(d.boot))
        if key in ("27db3c77","4c690ff4","ae4bf7a7"):
            self.assertEqual(edits("2_DP.BIN")[0x52428],"after_read")
            self.assertNotIn(0x52424,edits("2_DP.BIN"))
        if key=="27db3c77":
            self.assertEqual(rows[d.boot]["reader"],0x8c023b6e)
        if key=="2bd3b7a1":
            self.assertEqual(edits("2_DP.BIN")[0x4208],"after_copy")
            self.assertNotIn(0x4204,edits("2_DP.BIN"))
            altered=bytearray(d.get("2_DP.BIN"))
            altered[0x59aec]^=1
            with self.assertRaisesRegex(ValueError,"Planetweb copy"):
                r.launcher_sites(altered,False,True)
        if m["source"].startswith("df595930565f664e"):
            browser=next(row for row in m["rows"] if row["name"]=="2_DP.BIN")
            web=d.get(browser["name"])
            sites={site["offset"]:site["value"] for site in browser["sites"]}
            self.assertEqual(r.users(web,0x51e10),[94,76])
            self.assertNotIn(0x51e14,r.launcher_sites(web,False,True)[0])
            self.assertNotIn(0x51e10,sites)
            self.assertEqual(sites[0x51e14],"after_read")
            self.assertEqual(browser["reader"],0x8c1e3216)
            modified=bytearray(web)
            modified[0x1d3216]^=1
            with self.assertRaisesRegex(ValueError,"DreamKey reader"):
                r.launcher_sites(modified,False,True,True)
            modified=bytearray(web)
            modified[0x51dc6]^=1
            self.assertNotIn(0x51e14,r.launcher_sites(modified,False,True,True)[0])
            boot=m["rows"][0]
            self.assertIsNone(boot["network"])
            b=d.get(d.boot)
            sites=launcher_probes(b)
            self.assertEqual(set(sites.values()),{"modem_id","model_byte","reset_latch"})
            actual={s["offset"]:s["value"] for s in boot["sites"]}
            self.assertTrue(sites.items() <= actual.items())
            # A changed helper body, model read or extra reset must reject the pair.
            for off in [0x1c03a0,0x1e342c,0x1b38c0]:
                altered=bytearray(b)
                altered[off]^=1
                self.assertFalse(launcher_probes(altered))
            self.assertFalse(launcher_probes(b+struct.pack("<I",0xa0600480)))
        for row in m["rows"]:
            if not row["network"]:
                continue
            b=d.get(row["name"])
            self.assertEqual(hashlib.sha256(b).hexdigest(),row["sha256"])
            for s in row["sites"]:
                i=s["offset"]
                self.assertEqual(b[i:i+4].hex(),s["before"])
            network = row["network"]
            targets = {s["value"] for s in row["sites"]}
            if network["kind"] in ("bo_lan", "q3_lan"):
                self.assertTrue({"lan_open", "lan_send", "lan_buffer", "lan_close",
                                 "lan_complete", "quake_final"} <= targets)
                self.assertFalse({"opened","dte_close","dte_event"} & targets)
                if network["kind"] == "bo_lan":
                    self.assertEqual(sum(s["value"] == "bomber_adapter" for s in row["sites"]), 3)
                continue
            if "NET_DLL" in network.get("components", ()):
                self.assertIn("net_return", targets)
                self.assertIn("final", targets)
                self.assertEqual(network["workspace"],r.rt.modem_workspace(d.get("NET_DLL.BIN"),0x8ce00000))
                continue
            # The queue backing belongs to the displaced modem library,
            # never the active PPP buffers or the temporary GINSU copy.
            base = r.link_base(b)
            start = row["network"]["workspace"] - base
            self.assertGreaterEqual(start, 256)
            self.assertLessEqual(start + 1024, len(b))
            self.assertEqual(start % 4, 0)
            self.assertFalse(any(start - 3 <= site["offset"] < start + 1024
                                 for site in row["sites"]))
            for off in (start, next(site["offset"] for site in row["sites"]
                                    if site["value"] == "opened")):
                altered = bytearray(b)
                if off != start:
                    off = r.rt.word(b, off+8) - base + 44
                altered[off] ^= 1
                fix = {}
                self.assertIsNone(modem_sites(altered, fix, True))
                self.assertFalse(fix)
            # Corrupt only the original timer body, then introduce an
            # additional reset literal or DSP register. No partial writes.
            for off, replacement in [(row["network"]["timer"]-r.link_base(b),b"\0"*32),
                                     (256,struct.pack("<I",0xa0600480)),
                                     (256,struct.pack("<HHI",0xd100,9,0xa0600404))]:
                fix={}
                altered=b[:off]+replacement+b[off+len(replacement):]
                self.assertIsNone(modem_sites(altered,fix,True))
                self.assertFalse(fix)


if __name__=="__main__":
    unittest.main()
