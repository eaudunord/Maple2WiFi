"""Stage signed GitHub release files offline. The caller supplies signing objects."""
import json
import shutil
from pathlib import Path
from cryptography.hazmat.primitives import serialization
import firmware_feed
import device_feed
import patch_http
from tools import patch_manifest as m
from tools.package_beta import verify_loader


def stage(root, output, config, loader, device, firmware):
    """Build into an empty directory. Never read private keys from the checkout."""
    root = Path(root)
    output = Path(output)
    loader = Path(loader)
    tag = config["tag"]
    url = f"https://raw.githubusercontent.com/{config['repo']}/refs/tags/{tag}/"
    installer = (root/'firmware/Maple2WiFi.uf2').read_bytes()
    signed = firmware_feed.sign(config, installer, firmware)
    release = json.loads(signed)["firmware"]
    channel, app = device_feed.channel(release, installer, device)
    pub = device.public_key().public_bytes(serialization.Encoding.X962,
                                            serialization.PublicFormat.UncompressedPoint)
    m.require(",".join(map(str, pub)) in (root/'firmware/feed_key.h').read_text(), "Wrong device signer")
    audit = m.read_json(root/'tools/manifest-example/source.json')
    audit.update(id="maple2wifi.official", name="Maple2WiFi", generation=config["generation"])
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for row in audit["patches"]:
            path = 'patches/packages/'+row['file']
            row["github"] = dict(repo=config["repo"], tag=tag, path=path)
            shutil.copyfile(root/path,folder/row["file"])
        (folder/'source.json').write_bytes(m.encode(audit))
        manifest = m.build(folder,output)
    manifest.update(tag=tag, package_index=url+"index.json", loader=url+"loader/manifest.json",
                    firmware=url+"firmware/manifest.json")
    (output/'manifest.json').write_bytes(m.encode(manifest))
    m.verify(output)
    for name,key in [('firmware',firmware),('device',device)]:
        pem = key.public_key().public_bytes(serialization.Encoding.PEM,
                                            serialization.PublicFormat.SubjectPublicKeyInfo)
        m.require(pem==(root/(name+'-public.pem')).read_bytes(), 'Unexpected signing identity')
    (output/'device.txt').write_bytes(channel)
    (output/'firmware').mkdir()
    (output/'firmware/manifest.json').write_bytes(signed)
    (output/'firmware'/(m.sha(app)+'.bin')).write_bytes(app)
    patch_http.export(root/'patches/packages',output,device)
    rows = m.read_json(output/'index.json')
    details = {r['sha256']:r for r in manifest['patches']}
    for row in rows:
        row['url'] = url+row['url']
        row['package_url'] = url+'patches/packages/'+row['file']
        for field in ['resident_hook','resident_hook_bytes','resident_bytes']:
            row[field] = details.get(row['sha256'],{}).get(field)
    (output/'index.json').write_bytes(m.encode(rows))
    descriptor = (loader/'loader.idx').read_bytes()
    blob = descriptor[32:64].hex()+'.lz4'
    verify_loader(descriptor+(loader/blob).read_bytes())
    (output/'loader').mkdir()
    for name in ('loader.idx',blob):
        shutil.copyfile(loader/name,output/'loader'/name)
    info = m.read_json(loader/'manifest.json')
    m.require(info['compressed_sha256']==descriptor[32:64].hex() and
              info['sha256']==descriptor[64:96].hex(), 'Loader metadata mismatch')
    info.update(tag=tag, url=url+'loader/'+blob, min_firmware=int.from_bytes(descriptor[96:100],'little'))
    (output/'loader/manifest.json').write_bytes(m.encode(info))
