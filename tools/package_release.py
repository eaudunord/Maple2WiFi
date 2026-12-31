"""Build the player ZIP outside the checkout from the verified local release files."""
import base64
import json
import re
import struct
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED
from markdown_it import MarkdownIt
from package_beta import ROOT, assemble, require, dual_application

CURRENT = ROOT.parent / 'dist/current'
INSTALLER = 'adf0dffd04281956ea5644cfc58afef6ed37bdfe8fce7eed3be1350d4c10a26e'


def readme(rows):
    source = (ROOT/'README.md').read_text(encoding='utf8').split('## Making your own')[0]
    source = source.replace('(patches/packages/README.md)', '(#games)')
    source = source.replace('The [hardware notes]', 'The [online hardware notes]')
    source += '\n## Supported games\n\nMatch your disc region and version. The patch selects the connection automatically. A matching file does not guarantee that a game server is online.\n\n'
    source += '| Game | File in M2W | What the game sees |\n|---|---|---|\n'
    for row in rows:
        label = re.sub(r'\[(.*?)\]\(.*?\)',r'\1',row['connection'])
        source += f"| {row['game']} | {Path(row['sd_path']).name} | {label} |\n"
    source += '\n[Back to the top](#start) | [Maple2WiFi source and patch reports](https://github.com/eaudunord/Maple2WiFi) | [Card Manager source](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle)\n'
    md = MarkdownIt('commonmark',{'html':False}).enable('table')
    tokens = md.parse(source)
    for token in tokens:
        for part in token.children or []:
            if part.type=='image':
                data = (ROOT/part.attrGet('src')).read_bytes()
                part.attrSet('src','data:image/png;base64,'+base64.b64encode(data).decode())
            if part.type=='link_open':
                url = part.attrGet('href')
                if not url.startswith(('#','https://','http://')):
                    part.attrSet('href','https://github.com/eaudunord/Maple2WiFi/blob/main/'+url)
    body = md.renderer.render(tokens,md.options,{})
    body = body.replace('<h2>Supported games','<h2 id="games">Supported games')
    return ('''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Maple2WiFi | Getting started</title>
<style>
*{box-sizing:border-box}body{margin:auto;max-width:880px;padding:0 5% 60px;background:#f6fafb;color:#152937;font:17px/1.58 "Segoe UI",sans-serif}
h1{font-size:2.35em;background:#0a1923;color:#6fe0cc;padding:20px 5%;border-bottom:4px solid #51cbb7;margin:0 -5% 28px}
h2{line-height:1.25;margin:42px 0 18px}h3{margin-top:30px;color:#145953}a{color:#00655b}li{margin-bottom:9px}
img{max-width:100%;display:block;margin:24px auto}th,td{padding:10px 12px;border-bottom:1px solid #c0d5da;vertical-align:top;text-align:left}th{background:#d9eeee}
table{width:100%;border-collapse:collapse;font-size:.94em}tr:nth-child(even){background:white}code,td,li{overflow-wrap:anywhere}
@media(max-width:600px){body{font-size:16px}th,td{padding:6px}table{table-layout:fixed}}
@media print{img{max-height:40vh}tr,img{break-inside:avoid}}
</style><body id="start">'''+body+'</body></html>').encode()


def build():
    fw = (CURRENT/'Maple2WiFi-Release.uf2').read_bytes()
    require(sha256(fw).hexdigest()==INSTALLER,'Unverified operator firmware')
    app,_ = dual_application(fw)
    require(len(app)<=644*1024 and app.count(b'M2WPAIR1')==1 and
            struct.unpack_from('<II',app,app.index(b'M2WPAIR1')+8)==(2148073559,5),'Firmware or loader mismatch')
    dest = CURRENT/'Maple2WiFi-Release.zip'
    with TemporaryDirectory(dir=CURRENT) as tmp:
        stage = Path(tmp)/dest.name
        snapshot = Path(tmp)/'checks.zip'
        assemble(ROOT/'build/loader5-beta', ROOT/'firmware/Maple2WiFi.uf2', ROOT/'build/test4-timing.json',snapshot)
        with ZipFile(snapshot) as kit, ZipFile(stage,'w',ZIP_DEFLATED,compresslevel=5) as out:
            rows = json.loads(kit.read('PATCHES.json'))
            out.writestr('README.html',readme(rows))
            out.writestr('Maple2WiFi.uf2',fw)
            out.writestr('Maple2WiFi-Game.cdi',kit.read('Maple2WiFi-Game.cdi'))
            for row in rows:
                name = row['sd_path']
                require(kit.read(name)==(CURRENT/name).read_bytes(),name)
                out.writestr(name,kit.read(name))
            for name in ['COPYING','LICENSE','CREDITS.md','OdibeeSans-OFL.txt','game/shared/Rajdhani-OFL.txt',
                         'firmware/vendor/dc-picolink/LICENSE']:
                out.writestr('Licenses/'+name,kit.read(name))
            for name in kit.namelist():
                if name.startswith('notices/'):
                    out.writestr('Licenses/firmware/'+name,kit.read(name))
            cm = CURRENT/'CardManager'
            require((cm/'tools/openMenu/M2W.BIN').read_bytes()==kit.read('M2W.BIN'),'Card Manager loader mismatch')
            require((cm/'GDMENUCardManager.exe').is_file() and (cm/'LICENSE').is_file(),'Missing Card Manager')
            for p in sorted(cm.rglob('*')):
                if not p.is_file() or p.suffix.lower()=='.pdb' or p.name=='.gitignore':
                    continue
                name = p.relative_to(CURRENT).as_posix()
                if p.parent==cm:
                    require(p.suffix.lower() in {'.dll','.exe','.json','.config','.bin','.txt'} or p.name=='LICENSE',name)
                else:
                    require(name.startswith(('CardManager/tools/openMenu/','CardManager/tools/gdMenu/')),name)
                    require(p.suffix.lower() in {'.bin','.gdi','.dat','.pvr','.png','.iso','.raw','.fnt','.txt','.vmu'}
                            or p.name.lower()=='theme.ini',name)
                out.write(p,name)
        with ZipFile(stage) as z:
            require(z.testzip() is None,'Release ZIP check failed')
            require(sum(n.endswith('.M2W') for n in z.namelist())==36,'Patch count')
            (CURRENT/'README.html').write_bytes(z.read('README.html'))
        stage.replace(dest)
    digest = sha256(dest.read_bytes()).hexdigest()
    dest.with_suffix('.zip.sha256').write_text(digest+'  '+dest.name+'\n',encoding='ascii')
    print(dest.name,dest.stat().st_size,digest)


if __name__=='__main__':
    build()
