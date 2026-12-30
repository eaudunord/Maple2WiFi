import json
from pathlib import Path
import tempfile
import unittest

import firmware_feed as f


ROOT = Path(__file__).resolve().parents[1]


class FirmwareFeed(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.cache = Path(tmp.name)
        self.key = f.Ed25519PrivateKey.generate()
        self.config = f.read_json(ROOT / "tools/firmware-example.json")
        self.data = (ROOT / "firmware/Maple2WiFi.uf2").read_bytes()
        self.url = "https://example.org/firmware/manifest.json"
        self.doc = f.sign(self.config, self.data, self.key)
        self.calls = []

    def get(self, url, limit):
        self.calls.append(url)
        return self.doc if url == self.url else self.data

    def fetch(self):
        return f.fetch(self.url, self.cache, self.key.public_key(), self.get)

    def test_tag_and_repeat(self):
        self.config.pop("commit", None)
        self.config["tag"] = "fw-v1"
        self.doc = f.sign(self.config, self.data, self.key)
        release, path = self.fetch()
        self.assertIn("/refs/tags/fw-v1/firmware/Maple2WiFi.uf2", release["url"])
        self.assertEqual(path.read_bytes(), self.data)
        self.calls.clear()
        self.fetch()
        self.assertEqual(self.calls, [self.url])
        self.assertFalse(list(self.cache.rglob("ota-request")))

    def test_signature_and_image(self):
        with self.assertRaisesRegex(ValueError, "signature"):
            f.fetch(self.url, self.cache, f.Ed25519PrivateKey.generate().public_key(), self.get)
        doc = json.loads(self.doc)
        doc["firmware"]["rollback"] = True
        valid = self.doc
        self.doc = f.encode(doc)
        with self.assertRaisesRegex(ValueError, "signature"):
            self.fetch()
        self.assertEqual(self.calls, [self.url, self.url])
        self.doc = valid
        self.data = self.data[:-512]
        with self.assertRaisesRegex(ValueError, "digest"):
            self.fetch()
        with self.assertRaises(ValueError):
            f.sign(self.config, self.data, self.key)
        self.assertFalse((self.cache / "current.json").exists())

    def test_rollback_policy(self):
        # Signing must reject a version that differs from the compiled image.
        with self.assertRaisesRegex(ValueError, "Compiled release"):
            f.sign(dict(self.config, release=self.config["release"]+1), self.data, self.key)
        self.doc = f.sign(dict(self.config, generation=2), self.data, self.key)
        self.fetch()
        # Model the cache after a newer version has already been installed.
        state = self.cache / "current.json"
        record = f.read_json(state)
        record["release"] += 1
        record["manifest"] = "0"*64
        state.write_bytes(f.encode(record))
        for gen in (1, 2, 3):
            self.doc = f.sign(dict(self.config, generation=gen), self.data, self.key)
            with self.assertRaises(ValueError):
                self.fetch()
        self.doc = f.sign(dict(self.config, generation=3, rollback=True,
                               rollback_reason="Trial rollback"), self.data, self.key)
        self.assertTrue(self.fetch()[0]["rollback"])
