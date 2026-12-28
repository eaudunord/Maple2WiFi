"""Verify the published bundles without any user profiles or game files."""
from pathlib import Path
import tempfile
import unittest

from patch_service import Service, developer_package
from setup_server import prepare, ROOT


class PublicCheckpoint(unittest.TestCase):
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
