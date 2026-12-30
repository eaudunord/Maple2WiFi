"""Build a Maple2WiFi static source from publisher.json. Nothing is uploaded."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import tempfile
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec

import loader_feed
import patch_http
import publish_release
import release_policy as rp
from release_policy import require


def read(path):
    def unique(items):
        result = dict(items)
        require(len(result) == len(items), f"Duplicate property in {path.name}")
        return result
    return json.loads(path.read_text(encoding="utf8"), object_pairs_hook=unique)


def signing_identity(folder):
    folder.mkdir(parents=True, mode=0o700, exist_ok=True)
    path = folder/"publisher.pem"
    if not path.exists():
        require(not any(folder.glob('history-*.json')), "Restore the original publisher backup before continuing")
        key = ec.generate_private_key(ec.SECP256R1())
        with os.fdopen(os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY | getattr(os,'O_BINARY',0), 0o600),'wb') as f:
            f.write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                                      serialization.NoEncryption()))
    return serialization.load_pem_private_key(path.read_bytes(), password=None)


def aliases(project, identity, key, channel):
    known = {"maple2wifi":"b230d9dcc7a684ac9dda436b09dc6a14", identity:rp.publisher(key,channel)}
    for file in (project/"publishers").glob("*.json"):
        doc = read(file)
        alias = file.stem
        require(re.fullmatch('[a-z][a-z0-9-]{0,31}',alias) and alias not in known and doc['format']==1,
                f"Invalid or reserved publisher alias {alias}")
        point = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),bytes.fromhex(doc["key"]))
        # A mirror's patch signer is not its firmware or loader publisher.
        require(doc.get("updates") in (None,"official"), "Unknown update publisher")
        known[alias] = known["maple2wifi"] if doc.get("updates")=="official" else rp.publisher(point,doc.get("channel",0))
    return known


def bound(word):
    if word.isdecimal():
        rp.number(int(word))
        return int(word)
    rp.number(word)
    return word


def parse_range(text, kind, known):
    parts = text.split() if isinstance(text,str) else []
    require(len(parts) in (2,3) and parts[0].endswith('/'+kind) and parts[1].startswith('>='),
            f"Expected publisher/{kind} >=VERSION with an optional <VERSION")
    name = parts[0].split('/')[0]
    require(parts[0]==name+'/'+kind and name in known, f"Unknown publisher {name}. Add publishers/{name}.json")
    result = dict(publisher=known[name], min=bound(parts[1][2:]))
    if len(parts)==3:
        require(parts[2].startswith('<'), "Upper version must be exclusive")
        result["before"] = bound(parts[2][1:])
    return result


def rules(component, config, known, channel):
    deps = config["requires"]
    patch = component=="patch"
    fields = {"firmware","loader"} if patch else ({"firmware"} if component=="loader" else {"loader"})
    rows = []
    for group in deps if isinstance(deps,list) else [deps]:
        require(isinstance(group,dict), "Use an object for each tested combination")
        if patch and set(group)=={"loader"}:
            group = dict(group,firmware="maple2wifi/firmware >=1")
        require(set(group)==fields, f"Expected {', '.join(sorted(fields))} in {component} requirements")
        lists = [k for k,v in group.items() if isinstance(v,list)]
        require(len(lists)<=1, "List complete firmware and loader combinations instead of two independent lists")
        choices = group[lists[0]] if lists else [None]
        require(choices, "Empty alternative list")
        for choice in choices:
            rows.append({k:parse_range(choice if k in lists else v,k,known) for k,v in group.items()})
    result = dict(protocol=1,accept=rows)
    if patch:
        result["version"] = config["version"]
    else:
        result["channel"] = channel
    rp.compile_policy(result,component)
    return result


def release(history, kind, data, config, policy, dependency=b''):
    require(isinstance(config,dict) and set(config)<={"file","requires","version","rollback"}
            and type(config.get("rollback",False)) is bool, f"Check {kind} settings")
    version = config["version"]
    require(isinstance(version,str), "Use semantic versions such as 1.2.0")
    number = rp.number(version)
    digest = sha256(data+rp.compile_policy(policy,kind)+dependency).hexdigest()
    record = history.setdefault(kind,dict(generation=0,versions={}))
    previous = record["versions"].get(version)
    require(previous in (None,digest), f"{kind} changed. Give it a new version")
    if record.get("version")!=version:
        lower = record["generation"] and number<rp.number(record["version"])
        require(bool(lower)==config.get("rollback",False), f"Set rollback only for an intentional {kind} downgrade")
        record.update(version=version,generation=record["generation"]+1,rollback=bool(lower))
        record["versions"][version]=digest
    return record


def build(project, output=None, home=None):
    project = Path(project).resolve()
    config = read(project/'publisher.json')
    require(isinstance(config,dict) and set(config)<={"id","name","description","channel","patches","loader","firmware"},
            "Unknown publisher.json fields")
    identity = config['id']
    require(isinstance(identity,str) and re.fullmatch('[a-z][a-z0-9-]{0,31}',identity) and identity!='maple2wifi',
            "Choose a short lowercase publisher ID. The name maple2wifi is reserved")
    channel = config.get("channel",0)
    root = (Path(home) if home else Path.home()/'.maple2wifi'/'publishers').resolve()
    private = root/identity
    require(not private.is_symlink(), "Choose a local publisher folder")
    files = sorted((project/"patches").glob("*.m2w"))
    contents = (["patches"] if files else [])+[x for x in ("loader","firmware") if x in config]
    require(contents and ("loader" in contents or "firmware" not in contents),
            "Provide patches, a loader, or a firmware and loader together")
    require("patches" not in config or files, "Missing patches/*.m2w")
    key = signing_identity(private)
    info = patch_http.source_info(key,config["name"],config["description"],contents,identity=identity,channel=channel)
    known = aliases(project,identity,key,channel)
    state = private/f"history-{channel}.json"
    history = read(state) if state.exists() else dict(publisher=known[identity],serial=0)
    require(history["publisher"]==known[identity], "Restore the original publisher backup")
    history["serial"]+=1
    out = Path(output).resolve() if output else project/'public'/f"{identity}-{channel}-{history['serial']}"
    require(not out.exists() and root!=out and root not in out.parents, "Use a new output directory outside private storage")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        work = Path(tmp)
        site = work/'site'
        if "loader" in contents:
            spec = config["loader"]
            policy = rules("loader",spec,known,channel)
            stage = (project/spec["file"]).read_bytes()
            rec = release(history,"loader",stage,spec,policy)
            loader = work/"loader"
            loader_feed.publish(stage,loader,rec['generation'],rp.number(spec["version"]),rec["rollback"],key,policy=policy)
            # Reuse identical signed descriptors. The paired firmware pins the signature too.
            idx = (loader/'loader.idx').read_bytes()
            prev = bytes.fromhex(rec.get('descriptor',''))
            if prev and prev[:128]==idx[:128]:
                rp.verify_loader(prev,key.public_key())
                idx = prev
                (loader/'loader.idx').write_bytes(idx)
                meta = read(loader/'manifest.json')
                meta['signature']=idx[128:192].hex()
                (loader/'manifest.json').write_text(json.dumps(meta,indent=2)+'\n',encoding='utf8')
                (loader/'LOADER.BIN').write_bytes(idx+(loader/meta['url']).read_bytes())
            rec['descriptor']=idx.hex()
            if "firmware" in contents:
                spec = config["firmware"]
                policy = rules("firmware",spec,known,channel)
                image = project/spec["file"]
                # A rollback re-signs the same loader with a newer generation.
                # Its version already binds its bytes and policy in this history.
                rec = release(history,"firmware",image.read_bytes(),spec,policy,config["loader"]["version"].encode())
                request = dict(version=spec["version"],generation=rec["generation"],rollback=rec["rollback"],
                               tag='v'+spec["version"],dependencies=policy)
                publish_release.publish(request,image,loader,site,key)
            else:
                shutil.copytree(loader,site/'loader')
        if files:
            policies = None
            if 'patches' in config:
                policies = {}
                for name,spec in config["patches"].items():
                    require(set(spec)=={"version","requires"}, f"Check version and requires for {name}")
                    policies[name] = rules("patch",spec,known,channel)
            patch_http.export(project/'patches',site,key,policies)
        (site/'source.json').write_bytes(info)
        public_config = dict(config)
        for kind in ("loader","firmware"):
            if kind in config:
                public_config[kind] = {k:v for k,v in config[kind].items() if k!="file"}
        (site/'releases.json').write_text(json.dumps(public_config,indent=2,ensure_ascii=False)+'\n',encoding='utf8')
        with tempfile.NamedTemporaryFile('w',dir=private,delete=False,encoding="utf8") as f:
            json.dump(history,f,indent=2)
        os.replace(f.name,state)
        site.rename(out)
    return out


if __name__=='__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("project",type=Path,nargs="?",default=Path.cwd())
    p.add_argument("--out",type=Path)
    args=p.parse_args()
    try:
        path=build(args.project,args.out)
    except (OSError,ValueError,KeyError,TypeError,AttributeError,ImportError) as exc:
        p.error(str(exc))
    print(f"Publish only this folder\n{path}\nBack up your private .maple2wifi/publishers folder separately.")
