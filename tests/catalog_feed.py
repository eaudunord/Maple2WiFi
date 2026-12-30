"""Generate a test stream from the official catalog and optional staged kit."""
import json
from pathlib import Path
import shutil
import struct
import sys
import tempfile

repo = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(repo))
import publish
from tools.patch_manifest import package


def read(path):
    return json.loads(path.read_text(encoding="utf8"))


def catalog(out, kit=None):
    packages = repo/'patches/packages'
    index = read(repo/'index.json')
    files = {r['file'] for r in index}
    assert len(files) == len(index) == len({r['disc_sha256'][:8] for r in index})
    assert files == {p.name for p in packages.glob('*.m2w')}
    sites = [repo]
    if kit:
        rows = read(kit/'PATCHES.json')
        staged = {r['disc_sha256']: r for r in rows}
        assert len(rows) == len(staged) == len(index)
        sites.extend(kit/name for name in ('source-test','coordinated-source','policy-source','http-source'))
    with tempfile.TemporaryDirectory() as tmp:
        project = Path(tmp)/'sample'
        shutil.copytree(packages, project/'patches')
        config = read(repo/'tools/publisher-example/publisher.json')
        config['patches'] = {name:dict(version='1.0.0',requires=dict(loader='maple2wifi/loader >=2'))
                             for name in files}
        (project/'publisher.json').write_text(json.dumps(config))
        sites.append(publish.build(project, home=Path(tmp)/'private'))
        for row in index:
            raw, info = package(packages/row['file'])
            disc = info['disc_sha256']
            assert all(row[k] == info[k] for k in ('disc_sha256','sha256','bytes','boot_bytes','format'))
            if kit:
                r = staged[disc]
                assert r['sd_path'] == 'M2W/'+disc[:8].upper()+'.M2W'
                assert r['sha256'] == row['sha256']
                assert (kit/r['source']).read_bytes() == (kit/r['sd_path']).read_bytes() == raw
            for site in sites:
                key = bytes(130) if site==repo else read(site/'source.json')['key'].encode()
                wire = (site/'patches'/(disc+'.bin')).read_bytes()
                assert len(key)==130 and wire.endswith(raw)
                out.write(struct.pack('<I32sI',len(raw),bytes.fromhex(disc),info['boot_bytes']))
                out.write(raw+struct.pack('<I',len(wire))+wire+key)


if __name__ == '__main__':
    catalog(sys.stdout.buffer, Path(sys.argv[1]) if len(sys.argv)>1 and sys.argv[1] else None)
