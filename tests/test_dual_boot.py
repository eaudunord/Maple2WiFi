"""Run with two raw dual applications and the reviewed Pico2Maple-W UF2."""
import hashlib
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from dual_boot import build, relocate
from ota_service import DUAL, parse, STOCK_HASH


def check(raw,stock):
    # Independently model the 4 KiB sectors erased by a UF2 transfer.
    app,mode=parse(raw)
    assert mode==DUAL
    baseline=build(raw)
    assert parse(baseline)==(app,mode)
    assert len(baseline)==(50+len(app)//256)*512
    for pos in range(512,len(baseline),512):
        addr=struct.unpack_from("<I",baseline,pos+12)[0]-0x10000000
        assert addr<0xb9000 or 0x280000<=addr<0x281000 or 0x338000<=addr<0x33a000
    result=build(raw,stock)
    assert parse(result)==(app,mode)
    flash=bytearray(b"\x55"*4194304)
    touched=set()
    for i in range(512,len(result),512):
        addr=struct.unpack_from("<I",result,i+12)[0]-0x10000000
        assert not addr%256 and 0<=addr<len(flash)
        sector=addr&~4095
        if sector not in touched:
            flash[sector:sector+4096]=b"\xff"*4096
            touched.add(sector)
        flash[addr:addr+256]=result[i+32:i+288]
    for start,end in [(0xb9000,0x280000),(0x3f0000,0x400000)]:
        assert flash[start:end]==b"\x55"*(end-start)
    assert hashlib.sha256(flash[0x340000:0x3e7500]).hexdigest()==STOCK_HASH
    assert bytes.fromhex(STOCK_HASH) in app
    assert flash[0x280000:0x281000]==bytes(4096)
    assert flash[0x338000:0x33a000]==bytes(8192)
    for off in [12,544,1024+12,len(result)-512+32]:
        damaged=bytearray(result)
        damaged[off]^=1
        with unittest.TestCase().assertRaises(ValueError):
            parse(damaged)
    damaged=bytearray(stock)
    damaged[544]^=1
    with unittest.TestCase().assertRaises(ValueError):
        relocate(damaged)
    print("Dual UF2 checks passed",len(app),"application bytes")


if __name__=="__main__":
    for source in sys.argv[1:-1]:
        check(Path(source).read_bytes(),Path(sys.argv[-1]).read_bytes())
