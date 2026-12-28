"""Copy the private AFO-only openMenu test slot and update its M2W.BIN extent."""
from pathlib import Path
import hashlib,shutil,struct,sys
src,loader,dest=map(Path,sys.argv[1:])
head=bytearray((src/'track03.iso').read_bytes())
if hashlib.sha256(head).hexdigest()!='ab267a432d98befe67bfacd1040435975b51e1b9ef087fe3465649b6016ebe3e':
    raise ValueError("Expected original AFO-only menu")
record=head.index(b'M2W.BIN;1')-33
lba,size=struct.unpack_from('<I4xI',head,record+2)
offset=(lba-428324)*2048
capacity=(size+2047)//2048*2048
data=loader.read_bytes()
# Larger diagnostics need one extra sector. The verified menu has two
# identical copies of BG_R.PNG. Share one and move the adjacent META.DAT
# into the freed space. Only the private copy is modified.
expand=len(data)>capacity
if not 0<len(data)<=capacity+2048:raise ValueError("Size")
with (src/'track05.iso').open('rb') as f:
    f.seek(offset)
    if hashlib.sha256(f.read(size)).hexdigest()!='a37454c63a873e0a300a992571b0dbb473619319179f677eeafcf5a50e065f6f':
        raise ValueError("Loader mismatch")
    if any(f.read(capacity-size)):raise ValueError("Nonempty padding")
dest.mkdir(parents=True,exist_ok=False)
for name in ('disc.gdi','track01.iso','track02.raw','track04.raw','track05.iso'):
    shutil.copyfile(src/name,dest/name)
with (dest/'track05.iso').open('r+b') as f:
    if expand:
        def redirect(old,new,name,length):
            ids=struct.pack("<I",old)+struct.pack(">I",old)
            if head.count(ids)!=1:raise ValueError("Unexpected extent")
            pos=head.index(ids)
            if (head[pos+31:pos+31+len(name)]!=name or
                struct.unpack_from("<I",head,pos+8)[0]!=length):
                raise ValueError("Unexpected menu file")
            head[pos:pos+8]=struct.pack("<I",new)+struct.pack(">I",new)
        def read_at(block,n):
            f.seek((block-428324)*2048)
            result=f.read(n)
            if len(result)!=n:raise IOError("Truncated menu")
            return result
        if lba+capacity//2048!=529728 or read_at(534303,272197)!=read_at(535278,272197):
            raise ValueError("Unexpected menu layout")
        redirect(535278,534303,b"BG_R.PNG;1",272197)
        redirect(529728,535278,b"META.DAT;1",768)
        meta=read_at(529728,2048)
        f.seek((535278-428324)*2048)
        f.write(meta)
        if read_at(535278,2048)!=meta:raise IOError("Metadata readback")
        capacity+=2048
    f.seek(offset)
    f.write(data.ljust(capacity,b'\0'))
struct.pack_into('<I',head,record+10,len(data))
struct.pack_into('>I',head,record+14,len(data))
(dest/'track03.iso').write_bytes(head)
with (dest/'track05.iso').open('rb') as f:
    f.seek(offset)
    if f.read(len(data))!=data:raise IOError("Loader readback")
print(hashlib.sha256(data).hexdigest())
