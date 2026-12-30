"""Build a static paired release in a new directory. Never uploads files."""
import argparse
import getpass
import hashlib
import json
from pathlib import Path
import shutil
import tempfile

from cryptography.hazmat.primitives import serialization

import device_feed
from release_policy import number, publisher, require, verify_loader


def publish(config, uf2, loader, output, key, loader_key=None):
    require(not output.exists(), "Use a new release directory")
    require(set(config)=={'version','generation','rollback','tag','dependencies'}, "Unexpected or missing release fields")
    require(type(config["generation"]) is int and 0 < config["generation"] < 2**32 and
            type(config["rollback"]) is bool and isinstance(config["version"],str), "Invalid release")
    index=(loader/'loader.idx').read_bytes()
    ld,owner=verify_loader(index, loader_key or key.public_key())
    name=index[32:64].hex()+'.lz4'
    packed=(loader/name).read_bytes()
    require(len(packed)==int.from_bytes(index[20:24],'little') and hashlib.sha256(packed).digest()==index[32:64],
            "Loader content differs from descriptor")
    install=uf2.read_bytes()
    policy=config['dependencies']
    release=dict(config, publisher=publisher(key,policy['channel']), release=number(config['version']),
                 minimum_loader=1, recommended_loader=ld, loader_publisher=owner,
                 sha256=hashlib.sha256(install).hexdigest())
    channel,app=device_feed.channel(release,install,key,index,policy,loader_key)
    digest=hashlib.sha256(app).hexdigest()
    release['application_sha256']=digest
    output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        root=Path(tmp)/'site'
        (root/'firmware').mkdir(parents=True)
        (root/'loader').mkdir()
        (root/'firmware'/(digest+'.bin')).write_bytes(app)
        (root/'firmware/manifest.json').write_text(json.dumps(release,indent=2)+'\n',encoding='utf8')
        (root/'loader/loader.idx').write_bytes(index)
        (root/'loader'/name).write_bytes(packed)
        (root/'loader/LOADER.BIN').write_bytes(index+packed)
        if (loader/'manifest.json').is_file():
            shutil.copyfile(loader/'manifest.json',root/'loader/manifest.json')
        (root/'device.txt').write_bytes(channel)
        root.rename(output)
    return release


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ['config','uf2','loader','output']:
        p.add_argument(name,type=Path)
    p.add_argument('--key',required=True,type=Path)
    p.add_argument('--loader-public',type=Path)
    a=p.parse_args()
    signing_key=serialization.load_pem_private_key(a.key.read_bytes(),getpass.getpass().encode() or None)
    ld_key=serialization.load_pem_public_key(a.loader_public.read_bytes()) if a.loader_public else None
    print(json.dumps(publish(json.loads(a.config.read_text(encoding='utf8')),a.uf2,a.loader,a.output,signing_key,ld_key),indent=2))
