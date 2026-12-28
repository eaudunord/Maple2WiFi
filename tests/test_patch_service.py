import hashlib
import hmac
import json
from pathlib import Path
import socket
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from debug_server import decode
from patch_service import QUERY, Service, NAMES, bundle, publish, FULL, ROW, SIZE


class ServiceTest(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.path = root = Path(work.name)
        (root / "patch.key").write_bytes(bytes(range(32)))
        for i, name in enumerate(NAMES):
            (root / name).write_bytes(bytes([i])*128)
        (root / "abi.json").write_text(json.dumps(dict(id=1, sizes=[128]*3)))
        (root / "whitelist.json").write_bytes((ROOT / "whitelist.json").read_bytes())

    def test_on_demand_packages(self):
        import struct
        service = Service(self.path)
        folder = self.path / "packages"
        folder.mkdir()
        source = bytes(range(32))
        def ask(index, nonce=7, identity=source):
            return service.reply(QUERY.pack(b"GET3",nonce,index)+identity)
        self.assertIsNone(ask(1))
        self.assertEqual(ask(0)[:4], b"NONE")
        file = folder / "sample.m2w"
        header = struct.pack("<4sIII32s32s48s", b"MWP1",4096,137,1,source,bytes(32),b"Test")
        data = header + struct.pack("<IIB",55,1,88)
        file.write_bytes(data)
        self.assertEqual(ask(0,8)[:4],b"PUT3")
        file.write_bytes(data[:-1])
        replies = [ask(i,8) for i in range(32)]
        padded = b"".join(r[16:1040] for r in replies)
        self.assertEqual(padded,data.ljust(FULL,bytes(1)))
        msg = b"GET3"+struct.pack("<Q",8)+source+padded
        self.assertEqual(replies[-1][1040:],hmac.digest(service.key,msg,"sha256"))
        self.assertIsNone(ask(32,8))
        self.assertIsNone(ask(2,8,bytes(32)))
        self.assertEqual(ask(0,9)[:4],b"NONE")
        file.write_bytes(data)
        (folder/"copy.m2w").write_bytes(data)
        self.assertEqual(ask(0,10)[:4],b"NONE")

    def test_validation(self):
        s = Service(self.path)
        for packet in [b"", QUERY.pack(b"GET1", 123, 9), QUERY.pack(b"BAD1", 123, 0)]:
            self.assertIsNone(s.reply(packet))
        file = self.path / "whitelist.json"
        config = json.loads(file.read_text())
        config["games"][0][-1] = "chuchu"
        file.write_text(json.dumps(config))
        with self.assertRaises(ValueError):
            Service(self.path)

    def test_publish(self):
        s = Service(self.path)
        initial = s.revision
        payload = bytes(range(256))*20
        resident = self.path / "resident"
        resident.mkdir()
        (resident / "port.bin").write_bytes(payload)
        desc = {"ip_crc": 1, "1ST_READ.BIN":{"profile":[0,9000,3]},
                "primary_entry":0x8c010100, "entry":0x8c00c400,
                "resident_sha256":hashlib.sha256(payload).hexdigest()}
        path = resident / "port.json"
        path.write_text(json.dumps(desc))
        self.assertEqual(publish(self.path,resident,"A","Game"),initial+1)
        def reply(i):
            return s.reply(QUERY.pack(b"GET2",9,i))
        first = reply(0)
        self.assertEqual(s.revision,initial+1)
        publish(self.path,resident,"Y","Alternate")
        last = reply(31)
        data = b"".join(reply(i)[16:1040] for i in range(32))
        self.assertEqual(len(data),FULL)
        self.assertEqual(data[SIZE:SIZE+4],b"RES1")
        self.assertEqual(hmac.digest(s.key,first[4:12]+data,"sha256"),last[1040:])
        row = ROW.unpack_from(data,SIZE+16)
        self.assertEqual(row[5],zlib.crc32(payload))
        self.assertEqual(data[row[7]:row[7]+row[6]],payload)
        self.assertIsNone(reply(32))
        self.assertEqual(s.revision,initial+1)
        s.reply(QUERY.pack(b"GET2",10,0))
        self.assertEqual(s.revision,initial+2)
        self.assertEqual(s.full[SIZE+4],2)
        desc["entry"]+=5120
        path.write_text(json.dumps(desc))
        with self.assertRaises(ValueError):
            publish(self.path,resident,"A","Game")
        self.assertEqual(Service(self.path).revision,initial+2)

    def test_browser_trace(self):
        header = b"M2W1 seq=1 ms=50 session=0\n"
        frame = (b"PS_DTE module=2 polls=129 opens=1 api=0 get=1 put=1 status=0 event=0 "
                 b"timer_return=0 ticks=55553 submit=204 seq=257 tx=0 rx=255 closes=0 "
                 b"state=3 op=0 closing=0 connect=0\n")
        line = decode(header+frame)[1][1]
        self.assertEqual(line, "PS_BROWSER polls=129 opens=1 detected=1 selected=1 "
                         "detect_rc=unseen dial_arg=1 dial_rc=-1 probe_rc=unseen "
                         "factory=1 factory_hook=1 table_hook=1 copy_hook=1")
        captured = decode(header+frame.replace(b"rx=255",b"rx=1"))[1][1]
        self.assertEqual(captured,line.replace("dial_rc=-1","dial_rc=1"))
        for raw in (frame.replace(b"state=3",b"state=2"), frame.replace(b"module=2",b"module=1")):
            self.assertEqual(decode(header+raw)[1][1],raw.decode().strip())

    def test_loopback(self):
        ip = "127.0.0.1"
        proc = subprocess.Popen([sys.executable, "-B", ROOT / "debug_server.py",
            "--bind", ip, "--pico", ip, "--patches", self.path, "--logs", self.path],
            stdout=subprocess.PIPE, text=True)
        try:
            for _ in range(4):
                self.assertTrue(proc.stdout.readline())
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
                sock.settimeout(2)
                addr = ip, 47980
                sock.sendto(b"M2W1 seq=1 ms=1 session=0\nSCAN test\n", addr)
                pieces = {}
                for i in [4, 4, *range(9)]:
                    q = QUERY.pack(b"GET1", 1234567, i)
                    sock.sendto(q, addr)
                    r = sock.recv(1200)
                    self.assertEqual(r[:16], b"PUT1"+q[4:])
                    pieces[i] = r[16:1040]
                data = b"".join(pieces[i] for i in range(9))
                self.assertEqual(data, bundle(self.path))
                self.assertEqual(hmac.digest(bytes(range(32)), q[4:12]+data, hashlib.sha256), r[1040:])
                for i in range(32):
                    q = QUERY.pack(b"GET2", 42, i)
                    sock.sendto(q, addr)
                    r = sock.recv(1200)
                    self.assertEqual(r[:16], b"PUT2"+q[4:])
                    self.assertEqual(r[16:1040],Service(self.path).full[i*1024:i*1024+1024])
                self.assertIn("SCAN test", next(self.path.glob("*.log")).read_text())
        finally:
            proc.terminate()
            proc.wait(timeout=4)
            proc.stdout.close()


if __name__ == "__main__":
    unittest.main()
