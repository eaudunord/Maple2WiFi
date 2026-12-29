"""Verify the published bundles without any user profiles or game files."""
import hashlib
from pathlib import Path
import re
import tempfile
import unittest

from patch_service import Service, developer_package
from setup_server import prepare, ROOT


class PublicCheckpoint(unittest.TestCase):
    def test_downloads(self):
        folder = ROOT / "patches/packages"
        table = (folder / "README.md").read_text(encoding="utf8")
        rows = re.findall(r"/packages/([\w-]+[.]m2w)\) [|] `([0-9A-F]{8})[.]M2W`", table)
        expected = [(p.name, p.read_bytes()[16:20].hex().upper()) for p in folder.glob("*.m2w")]
        self.assertCountEqual(rows, expected)
        self.assertEqual(len(rows), len(set(rows)))
        self.assertIn(f"{len(rows)} experimental packages", table)

    def test_installer_matches_dcnet_packages(self):
        # The Pico selects the two WinCE transformations by full file hash.
        # A recompiled package or stale installer can silently break selection.
        from ota_service import DUAL, DUAL_PT, parse
        raw = (ROOT / "firmware/Maple2WiFi.uf2").read_bytes()
        self.assertEqual(raw[544:800], DUAL_PT)
        app, mode = parse(raw)
        self.assertEqual(mode, DUAL)
        for name in ("HundredSwords", "RuneJade"):
            data = (ROOT / "patches/packages" / (name + ".m2w")).read_bytes()
            self.assertTrue(hashlib.sha256(data).digest() in app, name)

    def test_private_server(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "server"
            prepare(root)
            service = Service(root)
            self.assertEqual(len(service.key), 32)
            with self.assertRaises(FileExistsError):
                prepare(root)
            self.assertEqual(service.key, Service(root).key)
            public = ROOT / "patches/packages"
            copies = root / "packages"
            self.assertEqual({p.name for p in public.glob("*.m2w")},
                             {p.name for p in copies.glob("*.m2w")})
            stems = set()
            for p in public.glob("*.m2w"):
                data = p.read_bytes()
                self.assertEqual(developer_package(copies, data[16:48]), data)
                self.assertNotIn(data[16:20], stems, "SD filename collision")
                stems.add(data[16:20])
            self.assertTrue(stems)
