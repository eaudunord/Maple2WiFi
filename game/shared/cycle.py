"""Compile the two ChuChu overlays without using game content."""
import struct,zlib,subprocess as sp
from pathlib import Path
here=Path(__file__).resolve().parent
out=[]
for name,address,limit in [('play',0x8c177ea0,0x8c178e2c),('web',0x8c00ca00,0x8c00d800)]:
    # Keep the explicit CLOSE inside the installed browser transfer size.
    flags=['-DBROWSER','-flto','-Wl,--defsym=web=1','-fno-guess-branch-probability',
           '-fno-tree-ter','-fno-move-loop-invariants','-fno-tree-tail-merge'] if name=='web' else []
    sp.run(['sh-elf-gcc','-ml','-m4-single-only','-Os','-fno-pic','-ffreestanding',
            '-fno-builtin','-nostdlib','-fstack-usage','-ffunction-sections','-fdata-sections',
            '-Wl,--gc-sections,-e,_image',f'-Wl,--defsym=payload={address},--defsym=limit={limit}',
            *flags,'-Wl,-T,'+str(here/'cycle.ld'),here/'cycle.c','-o',name+'.elf'],check=True)
    def output(tool,*args):
        return sp.check_output(['sh-elf-'+tool,*args,name+'.elf']).decode()
    Path(name+'.dis').write_text(output('objdump','-d'))
    sy=output('nm','-n')
    Path(name+'.sym').write_text(sy)
    symbols={n:int(v,16)for v,k,n in (s.split()for s in sy.splitlines()if s.strip())}
    assert symbols['_image']==address
    sp.run(['sh-elf-objcopy','-O','binary',name+'.elf',name+'.bin'],check=True)
    code=Path(name+'.bin').read_bytes()
    assert struct.unpack_from('<I',code)[0]==symbols['_activate']
    # Keep the Catalog 01 wire length for existing loaders. Fill the gap
    # before the 32-byte-aligned BSS only, never truncate a larger image.
    if name=='play' and len(code)<2452 and symbols['_bss_start']>=address+2452:
        code=code.ljust(2452,b'\0')
        Path(name+'.bin').write_bytes(code)
    # Retain the Catalog 03 transfer size for installed menus and Picos.
    if name=='web' and len(code)<3304:
        code=code.ljust(3304,b'\0')
        Path(name+'.bin').write_bytes(code)
    if name=='web' and len(code)%4:
        raise ValueError('DreamKey transfer needs whole words')
    out.append(code)
    print(name,len(code),'bytes',hex(zlib.crc32(code)),hex(symbols['_bss_start']),hex(symbols['_bss_end']))
with open('cycle_meta.h','w') as f:
    print('static const Pair initial_pair={'+','.join('{%d,0x%08xu}'%(len(x),zlib.crc32(x)) for x in out)+',0};',file=f)
with open('cycle_frames.h','w') as f:
    print('static const unsigned char cycle_frames[][208]={',file=f)
    for data in out:
        for i in range(0,len(data),192):
            head=struct.pack('>I4sII',0x33e0c081,b'PS01',zlib.crc32(data),i//192)
            print('{'+','.join(map(str,head+data[i:i+192]))+'},',file=f)
    print('};',file=f)
    print('#define CYCLE_SPLIT', (len(out[0])+191)//192,file=f)
