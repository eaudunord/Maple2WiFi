"""Pack locally built experimental residents into a private test loader."""
from pathlib import Path
import hashlib,json,sys,zlib

def generate(root):
    defs=[]
    rows=[]
    variants=[("ut","Unreal Tournament US"),("ps","Power Smash JP")]
    if (root/"ut_lan"/"port.json").exists():
        variants.insert(0,("ut_lan","Unreal Tournament US"))
        defs.append("#define UT_LAN_CHOICE 1")
    for name,label in variants:
        folder=root/name
        m=json.loads((folder/"port.json").read_text())
        code=(folder/"port.bin").read_bytes()
        if (hashlib.sha256(code).hexdigest()!=m["resident_sha256"] or
            not 0<len(code)<=5120 or not 0x8c00c400<=m["entry"]<0x8c00c400+len(code)):
            raise ValueError("invalid resident")
        _,length,crc=m["1ST_READ.BIN"]["profile"][:3]
        defs.append("static const uint8_t diag_"+name+"[]={")
        for j in range(0,len(code),32):
            defs.append(",".join(map(str,code[j:j+32]))+",")
        defs.append("};")
        fields=[m["ip_crc"],length,crc,m["primary_entry"],m["entry"],zlib.crc32(code),len(code)]
        if name=="ut_lan":
            lan_fields=fields[:4]
        if name=="ut" and variants[0][0]=="ut_lan" and fields[:4]!=lan_fields:
            raise ValueError("inconsistent UT boot images")
        rows.append("{"+",".join(map(hex,fields))+',diag_'+name+',"'+label+'"},')
    return "\n".join(defs+["static const Diagnostic diagnostics[]={"]+rows+["};",""])

if __name__=="__main__":
    Path(sys.argv[2]).write_text(generate(Path(sys.argv[1])),encoding="ascii")
