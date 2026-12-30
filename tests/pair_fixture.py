"""Prepare disposable host-only signing fixtures for test_pair.c."""
import hashlib
import json
import struct
import sys
from pathlib import Path
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, ed25519
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
import device_feed
import firmware_feed


def fixture(installer, folder):
    folder.mkdir(exist_ok=True, parents=True)
    key = ec.generate_private_key(ec.SECP256R1())
    public = key.public_key().public_bytes(serialization.Encoding.X962,
                                            serialization.PublicFormat.UncompressedPoint)
    header = bytearray((root/'loader/loader.idx').read_bytes()[:128])
    data = (root/'loader'/(header[32:64].hex()+'.lz4')).read_bytes()
    assert hashlib.sha256(data).digest()==header[32:64]
    struct.pack_into('<I',header,96,6)
    r,s = decode_dss_signature(key.sign(bytes(header), ec.ECDSA(hashes.SHA256())))
    descriptor = bytes(header)+r.to_bytes(32,'big')+s.to_bytes(32,'big')
    config = dict(repo='eaudunord/Maple2WiFi', tag='pair-test', generation=6,
                  release=6, version='6', notes='Host fixture', rollback=False,
                  minimum_loader=2, recommended_loader=2)
    doc = firmware_feed.sign(config, installer, ed25519.Ed25519PrivateKey.generate())
    channel, app = device_feed.channel(json.loads(doc)['firmware'],installer,key,descriptor)
    (folder/'feed_key.h').write_text('static const unsigned char feed_key[65]={' +
                                    ','.join(map(str, public))+'};\n')
    for name, contents in [('device.txt',channel), ('loader.idx',descriptor),
                           ('loader.lz4',data), ('application.bin',app)]:
        (folder/name).write_bytes(contents)


if __name__=='__main__':
    fixture(Path(sys.argv[1]).read_bytes(),Path(sys.argv[2]))
