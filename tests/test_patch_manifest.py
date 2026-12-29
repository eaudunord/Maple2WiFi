"""Offline source publishing and preference examples."""
import copy
import json
from pathlib import Path
import shutil
import tempfile
import unittest

from tools import patch_manifest as m


ROOT = Path(__file__).resolve().parents[1]
PACKAGES = ROOT / "patches/packages"


class PatchManifest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.out = self.root / "site"
        self.config = m.read_json(ROOT / "tools/manifest-example/source.json")
        self.row = self.config["patches"][0]
        shutil.copy(PACKAGES / self.row["file"], self.root)

    def build(self):
        (self.root / "source.json").write_bytes(m.encode(self.config))
        return m.build(self.root, self.out)

    def test_example(self):
        index = self.build()
        self.assertEqual(index, m.read_json(self.out / "manifest.json"))
        row = index["patches"][0]
        data = (self.out / row["url"]).read_bytes()
        meta = (self.out / row["details"]).read_bytes()
        self.assertEqual(row["sha256"], m.sha(data))
        self.assertEqual(row["details_sha256"], m.sha(meta))
        self.assertEqual(row["disc_sha256"], data[16:48].hex())
        details = json.loads(meta)
        for record in (row, details):
            self.assertEqual(record["resident_hook"], [
                dict(start="0x8c014000", end="0x8c0147fc")])
            self.assertEqual(record["resident_hook_bytes"], 2044)
            self.assertEqual(record["resident_bytes"], 11136)
        self.assertIn("_relay_end", details["hook_evidence"])
        self.assertEqual(details["package"]["writes"][1], dict(offset=16384, bytes=2048))
        self.assertIn("pt-BR", details["translations"])
        self.assertNotIn("file", details)
        with self.assertRaises(ValueError):
            self.build()

    def test_source_order_and_pin(self):
        self.config["patches"].append(dict(self.row, id="second"))
        index = self.build()
        disc = index["patches"][0]["disc_sha256"]
        # These publishers even claim the same ID. Only local handles matter.
        sources = [("community", index), ("default", copy.deepcopy(index))]
        handle, rows = m.resolve(disc, sources)
        self.assertEqual((handle, len(rows)), ("community", 2))
        self.assertEqual(m.resolve(disc, sources[::-1])[0], "default")
        handle, rows = m.resolve(disc, sources, ("default", "second"))
        self.assertEqual((handle, len(rows)), ("default", 1))
        self.assertEqual(m.resolve(disc, sources[:1], ("default", "second")), (None, []))
        self.assertEqual(m.resolve(disc[:8]+"0"*56, sources), (None, []))

    def test_reject_unreviewed_or_ambiguous_input(self):
        for changes in (dict(memory=None), dict(resident_hook=None), dict(hook_evidence=""),
                        dict(sha256="0"*64), dict(file="../test.m2w"),
                        dict(files=[]), dict(memory={"game": self.row["memory"]["game"]*2})):
            self.config["patches"] = [dict(self.row, **changes)]
            with self.assertRaises(ValueError):
                self.build()
            self.assertFalse(self.out.exists())
        self.config["patches"] = [self.row, self.row]
        with self.assertRaisesRegex(ValueError, "Duplicate patch id"):
            self.build()

    def test_all_downloads(self):
        config = m.draft(PACKAGES, "local.test", "ConexÃ£o")
        self.assertEqual(len(config["patches"]), len(list(PACKAGES.glob("*.m2w"))))
        for row in config["patches"]:
            data, info = m.package(PACKAGES / row["file"])
            self.assertEqual(row["sha256"], m.sha(data))
            if info["format"] == "MRL1":
                self.assertEqual(info["payload_bytes"], len(data)-128)
                self.assertEqual(info["staging_end"], "0x8c008000")
            else:
                self.assertTrue(info["writes"])

    def test_separate_lifetimes(self):
        spans = self.row["memory"]["game"]
        hook = self.row["resident_hook"]
        self.assertEqual(m.memory_report(dict(game=spans, browser=spans[:1]), hook),
                         (2044, 11136))
        self.assertEqual(m.memory_report({}, []), (0, 0))
        self.assertEqual(m.memory_report({}, hook), (2044, 2044))

    def test_hook_reserved_in_every_phase(self):
        hook = self.row["resident_hook"]
        with self.assertRaisesRegex(ValueError, "Overlap in resident_hook"):
            m.memory_report({}, hook + hook)
        phases = dict(game=self.row["memory"]["game"],
                      browser=[dict(start="0x8c0147fb", end="0x8c014800", purpose="scratch")])
        with self.assertRaisesRegex(ValueError, "Overlap in browser"):
            m.memory_report(phases, hook)
        extra = dict(start="0x8c015000", end="0x8c015010")
        self.assertEqual(m.memory_report({}, hook + [extra]), (2060, 2060))
        for start in ("0xac014000", "0x8c0147fc", "0x8c014800"):
            with self.assertRaises(ValueError):
                m.memory_report({}, [dict(hook[0], start=start)])

    def test_report_and_paired_server(self):
        from patch_service import developer_package
        row = self.build()["patches"][0]
        report = (self.out / row["report"]).read_text(encoding="utf8")
        for expected in ("2044 bytes", "11136 bytes", "0x8c0147fc", row["sha256"],
                         self.row["build"]["command"], "0x00118470", "0x00164440"):
            self.assertIn(expected, report)
        self.assertEqual(m.verify(self.out)[row["id"]], (self.out / row["url"]).read_bytes())
        choice = (self.out, row["id"], row["sha256"])
        dest = self.root / "paired"
        for bad in ([choice, choice], [(self.out, row["id"], "0"*64)]):
            with self.assertRaises(ValueError):
                m.stage(bad, dest)
            self.assertFalse(dest.exists())
        self.assertEqual(m.stage([choice], dest), 1)
        self.assertEqual(developer_package(dest, bytes.fromhex(row["disc_sha256"])),
                         (self.root / self.row["file"]).read_bytes())
        with self.assertRaises(ValueError):
            m.stage([choice], dest)

    def test_stale_snapshot(self):
        row = self.build()["patches"][0]
        for field in ("report", "details", "url"):
            path = self.out / row[field]
            original = path.read_bytes()
            path.write_bytes(original + b" ")
            with self.assertRaises(ValueError):
                m.verify(self.out)
            path.write_bytes(original)
        index = m.read_json(self.out / "manifest.json")
        index["patches"][0]["resident_hook_bytes"] += 1
        (self.out / "manifest.json").write_bytes(m.encode(index))
        with self.assertRaisesRegex(ValueError, "Index disagrees"):
            m.verify(self.out)

    def test_reproducible_and_plain(self):
        self.row["title"] = "<img> [fake](link)"
        first = self.build()
        other = self.root / "copy"
        self.assertEqual(first, m.build(self.root, other))
        row = first["patches"][0]
        self.assertEqual((self.out / row["report"]).read_bytes(), (other / row["report"]).read_bytes())
        self.assertNotIn("<img>", (other / row["report"]).read_text(encoding="utf8"))
        self.row["write_reasons"].pop("80")
        self.out = self.root / "bad"
        with self.assertRaisesRegex(ValueError, "write_reasons"):
            self.build()

    def test_independent_sources_and_staging(self):
        first = self.build()["patches"][0]
        package = next(p for p in PACKAGES.glob("*.m2w") if p.read_bytes()[:4] == b"MRL1")
        shutil.copy(package, self.root)
        # Synthetic metadata for a second publisher, solely to exercise this format.
        self.row.update(file=package.name, sha256=m.sha(package.read_bytes()), write_reasons={})
        self.out = self.root / "other"
        second = self.build()["patches"][0]
        self.assertIn("Loader staging only", (self.out / second["report"]).read_text(encoding="utf8"))
        choices = [(self.root / "site", first["id"], first["sha256"]),
                   (self.out, second["id"], second["sha256"])]
        self.assertEqual(m.stage(choices, self.root / "both"), 2)
        self.assertEqual(m.stage(choices[1:], self.root / "only-other"), 1)
