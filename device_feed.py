"""Build a small, signed Pico index from the verified public release artifacts."""
from pathlib import Path
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
import firmware_feed as fw
import ota_service
from tools import patch_manifest as m


def channel(release, installer, device_key):
    """Bind firmware, loader and all per-disc lookups to one release tag."""
    import re
    tag = release["tag"]
    m.require(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,47}",tag), "Invalid Pico tag")
    fw.check_image(installer)
    m.require(m.sha(installer) == release["sha256"], "Installer changed")
    app = bytes(ota_service.dual_application(installer)[0])
    fields = ["M2W2", release["generation"], release["release"], int(release["rollback"]),
              len(app), m.sha(app), tag]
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
