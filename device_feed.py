"""Build a small, signed Pico index from the verified public release artifacts."""
from pathlib import Path
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
import firmware_feed as fw
import ota_service
from tools import patch_manifest as m


def channel(release, installer, device_key, descriptor=None, policy=None, loader_key=None):
    """Bind firmware, loader and all per-disc lookups to one release tag."""
    import re
    tag = release["tag"]
    m.require(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,47}",tag), "Invalid Pico tag")
    fw.check_image(installer)
    m.require(m.sha(installer) == release["sha256"], "Installer changed")
    app = bytes(ota_service.dual_application(installer)[0])
    fields = ["M2W2", release["generation"], release["release"], int(release["rollback"]),
              len(app), m.sha(app), tag]
    if policy is not None:
        from release_policy import compile_policy, publisher, verify_loader, matches, number
        import struct
        rules=compile_policy(policy,"firmware")
        fw_version=number(release["version"])
        m.require(fw_version==release["release"] and descriptor is not None, "Expected exact paired versions")
        version,identity=verify_loader(descriptor, loader_key or device_key.public_key())
        m.require(matches(rules,identity,version) and
                  matches(descriptor[192:],publisher(device_key,policy["channel"]),fw_version),
                  "Both components must accept this exact combination")
        minimum=release["minimum_loader"]
        m.require(minimum==1 and version==release["recommended_loader"] and len(app)<=644*1024
                  and app.count(b"M2WPAIR1")==1 and app.index(b"M2WPAIR1")>=4096
                  and struct.unpack_from("<II",app,app.index(b"M2WPAIR1")+8)==(fw_version,minimum),
                  "Build policy firmware with the encoded version and M2W_MIN_LOADER=1")
        fields=["M2W4",*fields[1:-1],minimum,version,m.sha(descriptor[:192]),rules.hex(),tag]
    elif release.get("minimum_loader"):
        import struct
        from cryptography.hazmat.primitives.asymmetric.utils import encode_dss_signature
        m.require(descriptor is not None and len(descriptor)==192 and descriptor[:8]==b"M2WLD001",
                  "Supply the signed loader descriptor")
        sig = encode_dss_signature(int.from_bytes(descriptor[128:160],"big"),
                                   int.from_bytes(descriptor[160:],"big"))
        device_key.public_key().verify(sig, descriptor[:128], ec.ECDSA(hashes.SHA256()))
        number = struct.unpack_from("<I",descriptor,12)[0]
        minimum = release["minimum_loader"]
        m.require(minimum <= number == release["recommended_loader"] and
                  int.from_bytes(descriptor[96:100],"little")<=release["release"] and
                  len(app)<=644*1024 and app.count(b"M2WPAIR1")==1 and
                  struct.unpack_from("<II",app,app.index(b"M2WPAIR1")+8)==(release["release"],minimum),
                  "Incompatible firmware and loader")
        fields = ["M2W3",*fields[1:-1], minimum, number, m.sha(descriptor),tag]
    message = (" ".join(map(str, fields)) + "\n").encode("ascii")
    r,s = decode_dss_signature(device_key.sign(message, ec.ECDSA(hashes.SHA256())))
    return message + f"{r:064x}{s:064x}\n".encode(), app


def publish(folder, installer, device_key, fw_public):
    record = m.read_json(folder / "firmware/manifest.json")
    release = record["firmware"]
    fw_public.verify(bytes.fromhex(record["signature"]), fw.message(release))
    fw.check_image(installer)
    m.require(m.sha(installer) == release["sha256"], "Installer changed")
    app = bytes(ota_service.dual_application(installer)[0])
    m.require(not release.get("minimum_loader"), "Paired firmware needs the M2W3 release channel")
    patches = m.verify(folder)
    index = m.read_json(folder / "manifest.json")
    m.require(len(patches) == 1, "Test channel supports one installed patch")
    row = index["patches"][0]
    m.require(index["generation"] == release["generation"], "Publish matching test generations")
    fields = ["M2W1", release["generation"], release["release"], int(release["rollback"]),
              len(app), m.sha(app), row["release"], int(row["rollback"]), row["bytes"],
              row["disc_sha256"], row["sha256"]]
    message = (" ".join(map(str, fields)) + "\n").encode("ascii")
    signature = device_key.sign(message, ec.ECDSA(hashes.SHA256()))
    r, s = decode_dss_signature(signature)
    (folder / "device.txt").write_bytes(message + f"{r:064x}{s:064x}\n".encode())
    (folder / "firmware" / (m.sha(app)+".bin")).write_bytes(app)
    pub = device_key.public_key().public_bytes(serialization.Encoding.X962,
                                                 serialization.PublicFormat.UncompressedPoint)
    return pub
