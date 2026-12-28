"""Synthetic scattered CE pages. No game image or emulator required."""
import struct
import unittest
from game.runtime.rally import inspect_ram,sha


class RallyRuntime(unittest.TestCase):
    def test_relocated_pages(self):
        ram=bytearray(1<<24)
        driver=dict(physical_alias=0x8c001000,size=16,sha256=sha(bytes(16)))
        drivers={name:dict(driver,preferred=base) for name,base in
                 (("sh4ser.dll",0x1cc1000),("maple.dll",0x1c21000))}
        m=dict(os=dict(drivers=drivers),imports={},device_rva=0xfbd0)
        for i in range(14):
            m["imports"][i]=dict(thunk=0xc754+12*i,iat=0xe000+4*i,target_rva=0x2010+i*8)
            struct.pack_into("<8sI",ram,0x30754+12*i,bytes.fromhex("01d002602b400900"),
                             0x180e000+4*i)
            struct.pack_into("<I",ram,0x80000+4*i,0x1902010+i*8)
        ram[0x40bd0:0x40bea]="\\Device\\COM6\0".encode("utf-16le")
        r=inspect_ram(ram,m)
        self.assertEqual(r["thunk_pages"],[(0x8c030000,0x1800000)])
        self.assertEqual(r["resolved_pages"],[(0x8c080000,0x1900000)])
        self.assertEqual(r["device_pages"],[(0x8c040000,"COM6")])
        ram[0x30754]^=1
        ram[0x80034]^=1
        r=inspect_ram(ram,m)
        self.assertFalse(r["thunk_pages"] or r["resolved_pages"])
