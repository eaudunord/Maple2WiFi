"""Release policy tests use synthetic package label changes, never served to a console."""
import functools
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import tempfile
import threading
import unittest

from tools import patch_manifest as m, patch_sync as sync

ROOT = Path(__file__).resolve().parents[1]


class FeedTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.cache = self.root / "cache"
        self.config = m.read_json(ROOT / "tools/manifest-example/source.json")
        self.patch = self.config["patches"][0]
        self.original = (ROOT / "patches/packages" / self.patch["file"]).read_bytes()
        self.url = "https://publisher.example/test/manifest.json"
        self.requests = []

    def publish(self, generation, release=1, rollback=False, data=None):
        data = data or self.original
        self.config["generation"] = generation
        self.patch.update(release=release, rollback=rollback, sha256=m.sha(data))
        if rollback:
            self.patch["rollback_reason"] = "Regression in release 2"
        else:
            self.patch.pop("rollback_reason", None)
        (self.root / self.patch["file"]).write_bytes(data)
        (self.root / "source.json").write_bytes(m.encode(self.config))
        self.site = self.root / str(len(list(self.root.iterdir())))
        return m.build(self.root, self.site)["patches"][0]

    def get(self, url, limit):
        self.requests.append(url)
        if url.startswith("https://raw.githubusercontent.com/"):
            return self.original
        return (self.site / url.removeprefix(self.url.rsplit("/", 1)[0]+"/")).read_bytes()

    def sync(self):
        return sync.fetch(self.url, self.cache, self.get)

    def test_rollback(self):
        self.publish(1)
        one = self.sync()
        self.requests.clear()
        self.assertEqual(one, self.sync())
        self.assertEqual(self.requests, [self.url])
        changed = self.original[:80] + b"X" + self.original[81:]
        self.publish(2, 2, data=changed)
        self.assertEqual(m.verify(self.sync())[self.patch["id"]], changed)
        last = (self.cache / "current.json").read_bytes()
        for gen, release, error in [(1, 1, "Stale"), (2, 1, "generation"),
                                    (3, 1, "rollback"), (3, 2, "reused")]:
            self.publish(gen, release)
            with self.assertRaisesRegex(ValueError, error):
                self.sync()
            self.assertEqual((self.cache / "current.json").read_bytes(), last)
        self.publish(3, 1, True)
        restored = self.sync()
        self.assertEqual(m.verify(restored), m.verify(one))
        self.assertEqual(m.stage([(self.cache, self.patch["id"], m.sha(self.original))],
                                 self.root / "preview"), 1)
        self.assertTrue(m.read_json(restored / "manifest.json")["patches"][0]["rollback"])

    def test_tag_and_digest(self):
        self.patch["github"] = dict(repo="example/project", tag="v1.0", path="bin/test.m2w")
        row = self.publish(1)
        expected = "https://raw.githubusercontent.com/example/project/refs/tags/v1.0/bin/test.m2w"
        self.assertEqual(row["url"], expected)
        self.sync()
        self.assertIn(expected, self.requests)
        self.requests.clear()
        self.patch["description"] = "Updated instructions"
        self.publish(2)
        self.sync()
        self.assertNotIn(expected, self.requests)
        self.publish(3, 2, data=self.original[:80]+b"X"+self.original[81:])
        with self.assertRaisesRegex(ValueError, "Digest mismatch"):
            self.sync()
        self.assertEqual(m.read_json(self.cache / "current.json")["generation"], 2)

    def test_loopback(self):
        self.publish(1)
        handler = functools.partial(SimpleHTTPRequestHandler, directory=str(self.site))
        with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                url = f"http://127.0.0.1:{server.server_port}/manifest.json"
                self.assertEqual(m.verify(sync.fetch(url, self.cache)), m.verify(self.site))
            finally:
                server.shutdown()
                thread.join()
        with self.assertRaises(ValueError):
            self.sync()
        with self.assertRaises(ValueError):
            sync.validate_url("http://publisher.example/manifest.json")
