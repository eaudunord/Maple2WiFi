"""Assemble the build 5 offline beta from the tested boot and settings kits."""
import argparse
from hashlib import sha256
import io
import json
from pathlib import Path
import re
import shutil
import sys
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools import patch_manifest as audits
from ota_service import dual_application
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils

FW = 'ea7983577a287faf4801b48dee9262fbf99b46770093f6e00e323619c18b2e50'
BOOT_SOURCE = '0b7b3e447e31836ef245ce402441b23222be6e0dfc74d6b5eb88296706f25371'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def safe(name, data):
    require(not name.startswith('/') and '..' not in name and '\\' not in name and ':' not in name, name)
    if name in ('device-public.pem','firmware-public.pem'):
        from cryptography.hazmat.primitives import serialization
        key = serialization.load_pem_public_key(data)
        require(key.public_bytes(serialization.Encoding.PEM,serialization.PublicFormat.SubjectPublicKeyInfo)==data,name)
    else:
        require(not re.search(r'\.(pem|key|log|ini|ovpn|pfx)$', name, re.I), name)
    require(not re.search(rb'BEGIN [A-Z ]*PRIVATE KEY-----\s+[A-Za-z0-9+/]{32}|[A-Z]:[\\/]+Users[\\/]|/home/[^/\s]+/|/mnt/[a-z]/users/', data, re.I), name)


def verify_loader(data):
    public = (ROOT/'firmware/feed_key.h').read_text().split('{')[1].split('}')[0]
    point = bytes(int(x) for x in public.split(',') if x.strip())
    key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), point)
    sig = utils.encode_dss_signature(int.from_bytes(data[128:160], 'big'), int.from_bytes(data[160:192], 'big'))
    key.verify(sig, data[:128], ec.ECDSA(hashes.SHA256()))
    require(data[:8] == b'M2WLD001' and sha256(data[192:]).digest() == data[32:64], 'Loader payload')


def sources(boot):
    origin = boot/'source.zip'
    require(sha256(origin.read_bytes()).hexdigest() == BOOT_SOURCE, 'Unexpected source snapshot')
    result = io.BytesIO()
    with ZipFile(origin) as old, ZipFile(result, 'w', ZIP_DEFLATED) as z:
        names = set(old.namelist())
        names.update('firmware/' + name + '.h' for name in
                     ['sd_log', 'settings_backup', 'setup_extra', 'sources', 'wifi_wizard'])
        names.update(['tests/settings_card.h', 'tests/test_repository.c', 'tests/test_patch_http.py',
                      'tests/test_web_browser.py', 'patch_http.py', 'debug_server.py', 'SETTINGS-TEST.md'])
        for name in sorted(names):
            data = old.read(name) if name.startswith('build/') else (ROOT/name).read_bytes()
            safe(name, data)
            z.writestr(name, data)
    return result.getvalue()


def assemble(boot, firmware, timing_file, dest):
    files = {}

    def put(name, data):
        safe(name, data)
        require(name not in files, name)
        files[name] = data

    fw = firmware.read_bytes()
    require(sha256(fw).hexdigest() == FW, 'Build 5 firmware changed')
    dual_application(fw)
    put('Maple2WiFi.uf2', fw)
    checks = {line[66:]:line[:64] for line in (boot/'SHA256SUMS').read_text().splitlines() if line}

    def checked(name):
        data = (boot/name).read_bytes()
        require(sha256(data).hexdigest() == checks[name], name)
        return data

    for name in ('M2W.BIN', 'Maple2WiFi-Game.cdi', 'M2W/LOADER.BIN', 'COPYING'):
        put(name, checked(name))
    verify_loader(files['M2W/LOADER.BIN'])
    put('source.zip', sources(boot))
    for name in ('device.txt','device-public.pem','firmware-public.pem','firmware/manifest.json',
                 'loader/manifest.json','manifest.json','index.json','FEED-TEST.md','OTA.md'):
        put(name,(ROOT/name).read_bytes())
    for row in audits.read_json(ROOT/'manifest.json')['patches']:
        for name in (row['report'], row['details'], 'packages/'+row['sha256']+'.m2w'):
            put(name,(ROOT/name).read_bytes())
    put('START-HERE.md', (ROOT/'BETA.md').read_bytes())
    for name in ('LICENSE', 'CREDITS.md', 'OdibeeSans-OFL.txt', 'firmware/vendor/dc-picolink/LICENSE'):
        put(name, (ROOT/name).read_bytes())
    for p in (ROOT/'firmware/notices').glob('*.txt'):
        put('notices/'+p.name, p.read_bytes())
    for name in ('debug_server.py', 'patch_http.py', 'tools/patch_manifest.py', 'SETTINGS-TEST.md'):
        put('Server/'+name, (ROOT/name).read_bytes())

    audits.verify(ROOT)
    audited = {r['sha256']:r for r in audits.read_json(ROOT/'manifest.json')['patches']}
    rows = json.loads(checked('PATCHES.json'))
    require(len(rows)==36 and len(set(r['disc_sha256'] for r in rows))==36, 'Disc identity set changed')
    require({p.name for p in (ROOT/'patches/packages').glob('*.m2w')} ==
            {Path(r['source']).name for r in rows}, 'Package set changed')
    timing = json.loads(timing_file.read_bytes())
    require(set(timing) == {Path(r['source']).stem for r in rows}, 'Timing screen set changed')
    report = ['# Build 5 game patches', '',
              'The static Maple screen checks the stock disc and boot file. Flags are leads for testing.',
              'See TIMING.json for module hashes and candidate locations. Emulator and console coverage remain separate.', '',
              'Hook addresses use cached RAM and an exclusive end. Unknown means evidence is incomplete.',
              'SHA-256 values identify package files. Full disc hashes and sizes are in PATCHES.json.', '',
              '| Game | Connection | SD file | Permanent hook | Hook bytes | Peak resident bytes | Package SHA-256 |',
              '|---|---|---|---|---|---|---|']
    for row in rows:
        path = ROOT/row['source']
        data, info = audits.package(path)
        require(row['sha256']==info['sha256'] and row['disc_sha256']==info['disc_sha256'], path.name)
        require(row['sd_path']=='M2W/'+info['disc_sha256'][:8].upper()+'.M2W', path.name)
        require(checked(row['sd_path'])==data, path.name)
        put(row['sd_path'],data)
        put('Server/'+row['source'],data)
        screen = timing[path.stem]
        require(screen['package']==info['sha256'] and screen['disc']==info['disc_sha256'],path.name)
        row['timing_flags'] = {k:v['flags'] for k,v in screen['modules'].items() if v['flags']}
        row['boot_file'] = screen['boot']
        row['boot_sha256'] = screen['modules'][screen['boot']]['sha256']
        audit = audited.get(row['sha256'])
        match = audit is not None
        for field in ('resident_hook','resident_hook_bytes','resident_bytes','report','details'):
            row[field] = audit[field] if match else None
        hook = 'Unknown'
        if match:
            spans = ', '.join(a['start']+' to '+a['end'] for a in row['resident_hook'])
            hook = '['+spans+']('+audit['report']+')'
        row['source'] = 'Server/'+row['source']
        report.append('| '+' | '.join([row['game'], row['connection'], row['sd_path'], hook,
            str(row['resident_hook_bytes']) if match else 'Unknown',
            str(row['resident_bytes']) if match else 'Unknown', row['sha256']])+' |')
    report.extend(['', '## Timing checks to repeat', ''])
    for row in rows:
        for filename, flags in row['timing_flags'].items():
            report.append('- '+row['game']+' / '+filename+' / '+', '.join(flags))
    put('TIMING.json', audits.encode(timing))
    put('PATCHES.json',audits.encode(rows))
    put('GAMES.md',('\n'.join(report)+'\n').encode())
    put('SHA256SUMS',''.join(sha256(d).hexdigest()+'  '+n+'\n' for n,d in sorted(files.items())).encode())
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        stage = Path(tmp)/'beta.zip'
        with ZipFile(stage,'w',ZIP_DEFLATED) as z:
            for n,d in sorted(files.items()):
                z.writestr(n,d)
        with ZipFile(stage) as z:
            require(z.testzip() is None and all(z.read(n)==d for n,d in files.items()),'Archive verification')
        stage.replace(dest)
    print(dest, len(files), 'files', sha256(dest.read_bytes()).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--boot',type=Path,default=ROOT/'build/maple2wifi-dcload-auto')
    parser.add_argument('--firmware',type=Path,default=ROOT/'firmware/Maple2WiFi.uf2')
    parser.add_argument('--timing',type=Path,default=ROOT/'build/test4-timing.json')
    args = parser.parse_args()
    assemble(args.boot,args.firmware,args.timing,args.output)
