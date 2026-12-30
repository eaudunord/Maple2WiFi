"""Run from the repository with python -m unittest discover -s tests -p test_patch_http.py."""
import http.client
import json
from pathlib import Path
import tempfile
import threading
import unittest
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils
from patch_http import export, Files, ThreadingHTTPServer


class Quiet(Files):
    def log_message(self, *args):
        pass


class Source(unittest.TestCase):
    def test_public_objects(self):
        root = Path(__file__).resolve().parents[1] / 'patches/packages'
        key = ec.generate_private_key(ec.SECP256R1())
        with tempfile.TemporaryDirectory() as d, ThreadingHTTPServer(('127.0.0.1', 0), Quiet) as server:
            server.site = Path(d).resolve()
            n = export(root, server.site, key)
            (server.site / 'private.pem').write_bytes(b'fixture')
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()

            def get(path, status=200):
                c = http.client.HTTPConnection(*server.server_address, timeout=5)
                try:
                    c.request('GET', '/' + path)
                    response = c.getresponse()
                    self.assertEqual(response.status, status)
                    return response.read()
                finally:
                    c.close()

            try:
                metadata = json.loads(get('source.json'))
                self.assertEqual(metadata['provides'],['patches'])
                self.assertEqual(len(metadata['key']),130)
                rows = json.loads(get('index.json'))
                self.assertEqual(n, len(rows))
                for row in rows:
                    body = get('patches/' + row['disc_sha256'] + '.bin')
                    self.assertEqual(body[64:], (root / row['file']).read_bytes())
                    sig = utils.encode_dss_signature(int.from_bytes(body[:32], 'big'),
                                                     int.from_bytes(body[32:64], 'big'))
                    key.public_key().verify(sig, body[64:], ec.ECDSA(hashes.SHA256()))
                for path in ('private.pem', 'patches/../private.pem', 'patches/' + '0'*64 + '.bin'):
                    get(path, 404)
                print(n, 'HTTP patch downloads and signatures verified')
            finally:
                server.shutdown()
                thread.join()
