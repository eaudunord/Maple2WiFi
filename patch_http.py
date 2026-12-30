"""Serve or export a Maple2WiFi source. Only public feed objects are served."""
import argparse
import json
import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
from cryptography.hazmat.primitives import hashes, serialization as pem
from cryptography.hazmat.primitives.asymmetric import ec, utils
from tools.patch_manifest import package

ALLOWED = re.compile(r'device\.txt|firmware/[0-9a-f]{64}\.bin|packages/[0-9a-f]{64}\.m2w|'
                     r'loader/(?:loader\.idx|[0-9a-f]{64}\.lz4)|patches/[0-9a-f]{64}\.bin|index\.json')


def export(folder, site, key):
    """Rebuild patch objects. A dedicated site directory may also contain signed updates."""
    data_by_disc = {}
    for path in sorted(folder.glob('*.m2w')):
        data, info = package(path)
        disc = info['disc_sha256']
        if disc in data_by_disc:
            raise ValueError(f'Duplicate disc {disc} in {folder}')
        if not 128 < len(data) <= 32768:
            raise ValueError(f'Invalid package size for {path}')
        data_by_disc[disc] = (path.name, data, info)
    if not data_by_disc:
        raise ValueError(f'No .m2w files in {folder}')
    (site / 'patches').mkdir(parents=True, exist_ok=True)
    manifest = []
    for disc, (name, data, info) in data_by_disc.items():
        sig = key.sign(data, ec.ECDSA(hashes.SHA256()))
        r, s = utils.decode_dss_signature(sig)
        url = f'patches/{disc}.bin'
        tmp = (site / url).with_suffix('.new')
        tmp.write_bytes(r.to_bytes(32, 'big') + s.to_bytes(32, 'big') + data)
        tmp.replace(site / url)
        manifest.append(dict(file=name, url=url, **info))
    (site / 'index.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf8')
    return len(manifest)


class Files(BaseHTTPRequestHandler):
    def do_GET(self):
        if getattr(self.server, 'pico', self.client_address[0]) != self.client_address[0]:
            return self.send_error(403)
        name = self.path[1:]
        path = self.server.site / name
        if (not ALLOWED.fullmatch(name) or path.resolve() != path or not path.is_file()):
            return self.send_error(404)
        data = path.read_bytes()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json' if name == 'index.json' else 'application/octet-stream')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--packages', type=Path, default=Path('patches/packages'))
    p.add_argument('--site', type=Path, default=Path('build/local-source'))
    p.add_argument('--key', type=Path, default=Path.home()/'.maple2wifi'/'local-patches.pem')
    p.add_argument('--init-key', action='store_true', help='Create a new local key once, never overwrite')
    p.add_argument('--export-only', action='store_true')
    p.add_argument('--bind', default='127.0.0.1', help='Specify your PC LAN IPv4 address for hardware tests')
    p.add_argument('--port', type=int, default=8080)
    a = p.parse_args()
    site = a.site.resolve()
    if site in a.key.resolve().parents:
        p.error('Keep the private key outside the published directory')
    if a.init_key:
        a.key.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        key = ec.generate_private_key(ec.SECP256R1())
        flags = os.O_CREAT | os.O_EXCL | os.O_WRONLY | getattr(os, 'O_BINARY', 0)
        with os.fdopen(os.open(a.key, flags, 0o600), 'wb') as f:
            f.write(key.private_bytes(pem.Encoding.PEM, pem.PrivateFormat.PKCS8, pem.NoEncryption()))
    if not a.key.is_file():
        p.error('Use --init-key on first run')
    key = pem.load_pem_private_key(a.key.read_bytes(), password=None)
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        p.error('Expected a P-256 signing key')
    count = export(a.packages, site, key)
    print('Patch signing public key:', key.public_key().public_bytes(
        pem.Encoding.X962, pem.PublicFormat.UncompressedPoint).hex())
    print(count, 'signed patches in', site)
    if not a.export_only:
        with ThreadingHTTPServer((a.bind, a.port), Files) as server:
            server.site = site
            print(f'Base URL: http://{a.bind}:{server.server_port}/', flush=True)
            server.serve_forever()


if __name__ == '__main__':
    main()
