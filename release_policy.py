"""Compile explicit publisher and version constraints for the Pico. No network access."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import struct
from cryptography.hazmat.primitives import serialization, hashes
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import encode_dss_signature


def require(test, message):
    if not test:
        raise ValueError(message)


def number(v):
    """Stable, alpha.N, beta.N and rc.N form a single ordered subset of SemVer."""
    if type(v) is int:
        require(0 < v < 2**31, "Legacy build number out of range")
        return v
    match = re.fullmatch(r'(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-(alpha|beta|rc)\.(0|[1-9]\d*))?', str(v), re.ASCII)
    require(match, "Expected MAJOR.MINOR.PATCH or a numbered alpha, beta or rc")
    major, minor, patch = map(int, match.groups()[:3])
    phase, index = match.groups()[3:]
    require(major < 128 and minor < 256 and patch < 256 and int(index or 0) < 85, "Version field too large")
    tail = 255 if not phase else ('alpha', 'beta', 'rc').index(phase)*85+int(index)
    return (128+major)<<24 | minor<<16 | patch<<8 | tail


def display(n):
    if n < 2**31:
        return str(n)
    text=f"{(n>>24)&127}.{(n>>16)&255}.{(n>>8)&255}"
    tail=n&255
    if tail==255:
        return text
    return text+"-"+("alpha","beta","rc")[tail//85]+"."+str(tail%85)


def public(key):
    if isinstance(key, ec.EllipticCurvePrivateKey):
        key = key.public_key()
    require(isinstance(key, ec.EllipticCurvePublicKey) and isinstance(key.curve, ec.SECP256R1), "Expected a P-256 public key")
    return key.public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)


def publisher(key, channel=0):
    require(type(channel) is int and 0 <= channel <= 0xffffffff, "Invalid channel")
    return sha256(public(key)+struct.pack('<I', channel)).digest()[:16].hex()


def interval(row):
    require(isinstance(row, dict) and set(row) in ({"publisher","min"}, {"publisher","min","before"}), "Expected publisher, min and optional before")
    identity = row['publisher']
    require(isinstance(identity, str) and re.fullmatch('[0-9a-f]{32}', identity) and int(identity,16), "Invalid publisher ID")
    low = number(row["min"])
    high = number(row["before"]) if "before" in row else 0
    require(not high or high > low, "Empty dependency range")
    return struct.pack("<16sII", bytes.fromhex(identity), low, high)


def compile_policy(policy, component):
    patch = component == "patch"
    other = "loader" if component == "firmware" else "firmware"
    require(component in ("firmware","loader","patch") and isinstance(policy,dict) and
            set(policy) == {"protocol","accept","version" if patch else "channel"}, "Invalid policy fields")
    rows = policy["accept"]
    require(type(policy["protocol"]) is int and policy["protocol"] == 1, "Unsupported interface")
    require(isinstance(rows,list) and 1 <= len(rows) <= 4, "Specify one to four complete alternatives")
    packed = []
    for row in rows:
        require(isinstance(row,dict) and set(row)==({"firmware","loader"} if patch else {other}), "Incomplete or unknown dependency")
        packed.append(interval(row["firmware"])+interval(row["loader"]) if patch else interval(row[other]))
    require(len(set(packed)) == len(rows), "Duplicate alternative")
    if patch:
        return struct.pack('<8sII',b'M2WREQ01',number(policy['version']),1)+b''.join(packed).ljust(192,b'\0')
    require(type(policy["channel"]) is int and 0 <= policy["channel"] <= 0xffffffff, "Invalid channel")
    return struct.pack('<II',1,policy['channel'])+b''.join(packed).ljust(96,b'\0')


def matches(binary, identity, version):
    for off in range(8,104,24):
        who, low, high = struct.unpack_from("<16sII",binary,off)
        if who.hex() == identity and low <= version and (not high or version < high):
            return True
    return False


def verify_loader(data, key):
    require(len(data)==296 and data[:8]==b'M2WLD001', "Expected a policy-bearing loader index")
    require(sha256(data[192:]).digest()[:28]==data[100:128] and not any(data[96:100]), "Loader policy mismatch")
    sig = encode_dss_signature(int.from_bytes(data[128:160],"big"),int.from_bytes(data[160:192],"big"))
    key.verify(sig, data[:128],ec.ECDSA(hashes.SHA256()))
    return struct.unpack_from('<I',data,12)[0],publisher(key,struct.unpack_from('<I',data,196)[0])


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--public',type=Path,help='PEM public key')
    parser.add_argument('--channel',type=int,default=0)
    parser.add_argument('--version')
    parser.add_argument('--check',type=Path,help='JSON dependency policy')
    parser.add_argument('--component',choices=['firmware','loader','patch'])
    args = parser.parse_args()
    if args.public:
        key = serialization.load_pem_public_key(args.public.read_bytes())
        print('Publisher',publisher(key,args.channel))
        print('Source key',public(key).hex())
    if args.version:
        print(number(args.version))
    if args.check:
        print('Validated',len(compile_policy(json.loads(args.check.read_text(encoding='utf8')),args.component)),'bytes')
