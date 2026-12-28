"""Offline regression checks using local, unmodified GDIs and the plan report."""
import json
from pathlib import Path
import sys
import struct
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from library_plans import Disc,browser_sites,handoff,sha
rows=None


class TestPlans(unittest.TestCase):
    def test_preimages(self):
        if rows is None:
            self.skipTest("run with a local GDI manifest and plan report")
        seen=set()
        counts=[0,0]
        for row in rows:
            digest=row["sha256"]
            if digest in seen or not ("handoff" in row or "browser_plan" in row):
                continue
            seen.add(digest)
            data=Disc(sources[row["title"]]).get(row["module"])
            self.assertEqual(sha(data),digest)
            if "handoff" in row:
                counts[0]+=1
                at=row["handoff"]["offset"]
                self.assertEqual(handoff(data),row["handoff"])
                self.assertIsNone(handoff(data[:-1]))
                for off in (at,at+4,at+6,at+198):
                    b=bytearray(data)
                    b[off]^=1
                    self.assertIsNone(handoff(b))
            if "browser_plan" in row:
                counts[1]+=1
                self.assertEqual(browser_sites(data),row["browser_plan"])
                for site in row["browser_plan"]["sites"].values():
                    off=site["offset"]
                    b=bytearray(data)
                    b[off]^=1
                    with self.assertRaises((ValueError,struct.error,IndexError)):
                        browser_sites(b)
        self.assertTrue(all(counts))
        print("Distinct handoff and browser images checked",counts)


if __name__=="__main__":
    manifest,report=map(Path,sys.argv[1:])
    sources={j["title"]:Path(j["source"]) for j in json.loads(manifest.read_text("utf8"))}
    rows=json.loads(report.read_text("utf8"))
    unittest.main(argv=sys.argv[:1])
