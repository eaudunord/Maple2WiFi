"""Build the post-copy receiver. The loader gets metadata only."""
from pathlib import Path
import subprocess as sp,sys
here=Path(__file__).resolve().parent
handoff=(here.parent/'resident/handoff.s').read_text()
def insert(anchor,text):
    global handoff
    if handoff.count(anchor)!=1:raise ValueError(anchor)
    handoff=handoff.replace(anchor,text+'\n'+anchor)
insert('    mov.l .sp,r15','''    mov.l .worksp,r15
    mov.l .receiver,r0
    jsr @r0
    nop''')
insert('_transfer_end:', '''.worksp: .long 0xacf08000
.receiver: .long _run''')
Path('post.s').write_text(handoff)
Path('post.ld').write_text('''ENTRY(_transfer)
SECTIONS {
 . = 0xacf00000;
 .text : { *(.text.handoff) *(.text*) *(.rodata*) }
 .params : { *(.params) *(.data*) }
 .bss : { *(.bss*) *(COMMON) }
 ASSERT(. <= 0xacf04000, "overlaps Maple DMA scratch")
}''')
sp.run(['sh-elf-gcc','-ml','-m4-single-only','-Os','-nostdlib','-ffreestanding',
        *(['-DM2W_CATALOG'] if '--catalog' in sys.argv else []),*(['-DM2W_CHUCHU'] if '--cycle' in sys.argv else []),'-fno-pic','-fstack-usage','-I.','-Wl,-T,post.ld','post.s',here/'postcopy.c',
        '-lgcc','-o','post.elf'],check=True)
sp.run(['sh-elf-objcopy','-O','binary','post.elf','post.bin'],check=True)
sy={n:int(v,16) for v,k,n in (s.split() for s in sp.check_output(
    ['sh-elf-nm','post.elf']).decode().splitlines() if s.strip())}
b=Path('post.bin').read_bytes()
if sy['_transfer']!=0xacf00000:raise ValueError('Bad entry')
with open('stub.h','w') as f:
    for key in ['source','words','plan']+(['selection'] if '--catalog' in sys.argv else []):
        off=sy['_'+key]-sy['_transfer']
        if off%4 or off>=len(b):raise ValueError(key)
        print('#define OFFSET_'+key,off,file=f)
    print('static uint8_t stub[] __attribute__((aligned(32)))={',file=f)
    for i in range(0,len(b),24):print(','.join(map(str,b[i:i+24]))+',',file=f)
    print('0,0,0};',file=f)
print(len(b),'bytes of disposable receiver including fixups')
