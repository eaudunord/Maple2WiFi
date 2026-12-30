"""Sign an independent Dreamcast stage 2 release. Run with Python, cryptography and lz4."""
import argparse
import getpass
import hashlib
import json
from pathlib import Path
import struct

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
from game.shared.embed_loader import mode_offset


def publish(image, dest, generation, release, rollback, key, min_firmware=0, policy=None):
    import lz4.block
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("Expected device P-256 signing key")
    if not 0 < release <= 0xffffffff or not 0 < generation <= 0xffffffff:
        raise ValueError("Expected positive generation and release")
    from release_policy import compile_policy, publisher
    extension = compile_policy(policy, "loader") if policy is not None else b""
    if extension and (min_firmware or release < 0x80000000):
        raise ValueError("Use a semantic version and explicit firmware alternatives")
    offset = mode_offset(image)
    packed = lz4.block.compress(image, mode="high_compression", compression=12, store_size=False)
    if len(packed) > 44*3840:
        raise ValueError("Compressed loader exceeds the Pico cache budget")
    digest = hashlib.sha256(packed).digest()
    original = hashlib.sha256(image).digest()
    header = struct.pack("<8s6I32s32sI28x", b"M2WLD001", generation, release, int(rollback),
                         len(packed), len(image), offset, digest, original, min_firmware)
    if extension:
        header = header[:100]+hashlib.sha256(extension).digest()[:28]
    r, s = decode_dss_signature(key.sign(header, ec.ECDSA(hashes.SHA256())))
    signed = header + r.to_bytes(32, "big") + s.to_bytes(32, "big")
    name = digest.hex()+".lz4"
    info = dict(format="M2WLD001", generation=generation, release=release, rollback=rollback,
                min_firmware=min_firmware, bytes=len(image), sha256=original.hex(), mode_offset=offset, url=name,
                compressed_bytes=len(packed), compressed_sha256=digest.hex(),
                signature=signed[128:].hex())
    if extension:
        from release_policy import display
        info["version"]=display(release)
        info.update(publisher=publisher(key,policy["channel"]), dependencies=policy)
        signed += extension
    dest.mkdir(parents=True, exist_ok=False)
    (dest/name).write_bytes(packed)
    (dest/"manifest.json").write_text(json.dumps(info, indent=2)+"\n", encoding="ascii")
    (dest/"loader.idx").write_bytes(signed)
    (dest/"LOADER.BIN").write_bytes(signed+packed)
    return info


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--key", type=Path, required=True)
    parser.add_argument("--generation", type=int, required=True)
    parser.add_argument("--release", required=True, help="Build number or semantic version")
    parser.add_argument("--policy", type=Path)
    parser.add_argument("--rollback", action="store_true")
    parser.add_argument("--min-firmware", type=int, default=0)
    args = parser.parse_args()
    signing_key = serialization.load_pem_private_key(args.key.read_bytes(), getpass.getpass().encode() or None)
    from release_policy import number
    version = number(int(args.release) if args.release.isdecimal() else args.release)
    print(publish(args.stage.read_bytes(), args.destination, args.generation, version,
                  args.rollback, signing_key, args.min_firmware,
                  json.loads(args.policy.read_text(encoding="utf8")) if args.policy else None))
