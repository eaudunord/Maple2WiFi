"""Assemble the 0.9.0-beta.2 offline beta from the tested boot and settings kits."""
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

FW = '8e5a20d2088417fa9c6c329e8f2d7b419781a8602a57ba9f114a8c3e3e12c6ca'
BOOT_SOURCE = '2edc9e41ef62727a2daee25072afb2d75a4a23ecd7969dac69971aa694951e65'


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


# Include only the documentation images we intend to distribute.
GUIDE_IMAGES = tuple('docs/images/' + name + '.png' for name in (
    'address', 'backups', 'dual', 'launch', 'logs', 'more', 'networks',
    'sources', 'swap', 'transfers', 'trust', 'updates', 'wifi'))


def sources(boot):
    origin = boot/'source.zip'
    require(sha256(origin.read_bytes()).hexdigest() == BOOT_SOURCE, 'Unexpected source snapshot')
    result = io.BytesIO()
    with ZipFile(origin) as old, ZipFile(result, 'w', ZIP_DEFLATED) as z:
        names = set(old.namelist())
        names.update(GUIDE_IMAGES)
        names.update(["tests/test_native.c", "tests/test_kos_peer.c", "sdk/Makefile", "sdk/README.md"])
        for sub in ("include","examples","kos"):
            names.update(p.relative_to(ROOT).as_posix() for p in (ROOT/"sdk"/sub).iterdir()
                         if p.suffix in (".c",".h",".py"))
        names.update('firmware/' + name + '.h' for name in
                     ['sd_log', 'settings_backup', 'setup_extra', 'setup_trust', 'sources', 'wifi_wizard', 'feed_http', 'feed_response', 'release_policy'])
        names.update(['firmware/package_connection.h', 'tests/settings_card.h', 'tests/test_repository.c', 'tests/test_patch_http.py',
                      'tests/test_web_browser.py', 'publish.py', 'tests/test_publish.py', 'tests/catalog_feed.py', 'tests/test_catalog_feed.c', 'tools/publisher-example/publisher.json', 'release_policy.py', 'publish_release.py', 'RELEASE-POLICY.md', 'RELEASE-FORMAT.md', 'loader_feed.py', 'device_feed.py', 'firmware_feed.py', 'ota_service.py', 'game/shared/embed_loader.py', 'tools/patch_sync.py', 'tools/patch_manifest.py',
                      'tests/test_dc_gate.c', 'tests/test_repository.py', 'tests/test_pair.c', 'tests/pair_fixture.py', 'tests/test_sd_priority.py', 'tests/test_release_policy.py', 'tests/test_release_policy.c', 'patch_http.py', 'debug_server.py', 'SETTINGS-TEST.md'])
        names.update(['setup_pico.py','setup_sd.py','tests/test_dcnow.c','tests/test_dc_profile.c',
                      'tests/test_setup_session.c','tests/test_stock_upload.c','tests/test_stock_page.js',
                      'tools/policy-example/firmware.json','tools/policy-example/loader.json',
                      'tools/policy-example/patch.json','PATCH-SOURCES.md','SERVER.md'])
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
    require(sha256(fw).hexdigest() == FW, '0.9.0-beta.2 firmware changed')
    dual_application(fw)
    put('Maple2WiFi.uf2', fw)
    checks = {line[66:]:line[:64] for line in (boot/'SHA256SUMS').read_text().splitlines() if line}

    def checked(name):
        data = (boot/name).read_bytes()
        require(sha256(data).hexdigest() == checks[name], name)
        return data

    for name in ('M2W.BIN', 'Maple2WiFi-Game.cdi', 'M2W/LOADER.BIN', 'COPYING'):
        put(name, checked(name))
    signed_loader = files['M2W/LOADER.BIN']
    verify_loader(signed_loader)
    menu = files['M2W.BIN']
    require(signed_loader[:192] == (ROOT/'loader/loader.idx').read_bytes(), 'Loader index mismatch')
    require(int.from_bytes(signed_loader[12:16],'little') == 5 and
            menu[32776:32784] == bytes([5])+bytes(7) and
            sha256(menu[32784:]).digest() == signed_loader[64:96], 'Bundled loader mismatch')
    put('source.zip', sources(boot))
    for name in ('source.json','device.txt','device-public.pem','firmware-public.pem','firmware/manifest.json',
                 'loader/manifest.json','manifest.json','index.json','FEED-TEST.md','OTA.md','RELEASE-POLICY.md','RELEASE-FORMAT.md','PATCH-SOURCES.md'):
        put(name,(ROOT/name).read_bytes())
    for row in audits.read_json(ROOT/'manifest.json')['patches']:
        for name in (row['report'], row['details'], 'packages/'+row['sha256']+'.m2w'):
            put(name,(ROOT/name).read_bytes())
    put('game/shared/Rajdhani-OFL.txt', (ROOT/'game/shared/Rajdhani-OFL.txt').read_bytes())
    for name in GUIDE_IMAGES:
        put(name, (ROOT/name).read_bytes())
    put('START-HERE.md', (ROOT/'BETA.md').read_bytes())
    for name in ('LICENSE', 'CREDITS.md', 'OdibeeSans-OFL.txt', 'firmware/vendor/dc-picolink/LICENSE'):
        put(name, (ROOT/name).read_bytes())
    for p in (ROOT/'firmware/notices').glob('*.txt'):
        put('notices/'+p.name, p.read_bytes())
    for name in ('debug_server.py', 'patch_http.py', 'release_policy.py', 'tools/patch_manifest.py', 'SETTINGS-TEST.md', 'RELEASE-POLICY.md', 'PATCH-SOURCES.md', 'SERVER.md'):
        data = (ROOT/name).read_bytes()
        if name.endswith('.md'):
            data = data.replace(b'](docs/images/', b'](../docs/images/')
        put('Server/'+name, data)

    audits.verify(ROOT)
    audited = {r['sha256']:r for r in audits.read_json(ROOT/'manifest.json')['patches']}
    rows = json.loads(checked('PATCHES.json'))
    require(len(rows)==36 and len(set(r['disc_sha256'] for r in rows))==36, 'Disc identity set changed')
    require({p.name for p in (ROOT/'patches/packages').glob('*.m2w')} ==
            {Path(r['source']).name for r in rows}, 'Package set changed')
    timing = json.loads(timing_file.read_bytes())
    require(set(timing) == {Path(r['source']).stem for r in rows}, 'Timing screen set changed')
    report = ['# 0.9.0-beta.2 game patches', '',
              'Find your game and version, then use the SD file and connection shown on that row.',
              'The timing checks below flag code worth testing. They do not tell us how the game plays on a console. See TIMING.json for details.', '',
              'The permanent hook stays in memory while you play. The last address in each range is the first byte outside it. Unknown means we still need to check.',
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
    digest = sha256(dest.read_bytes()).hexdigest()
    dest.with_suffix(dest.suffix+'.sha256').write_bytes((digest+'  '+dest.name+'\n').encode())
    print(dest, len(files), 'files', digest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--boot',type=Path,default=ROOT/'build/loader5-beta')
    parser.add_argument('--firmware',type=Path,default=ROOT/'firmware/Maple2WiFi.uf2')
    parser.add_argument('--timing',type=Path,default=ROOT/'build/test4-timing.json')
    args = parser.parse_args()
    assemble(args.boot,args.firmware,args.timing,args.output)
