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
from debug_server import decode, package_offer, patch_line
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
        override=self.path/"other"
        override.mkdir()
        trial = Service(self.path,override)
        q = QUERY.pack(b"GET3",8,0)+source
        self.assertEqual(trial.reply(q)[:4],b"NONE")
        (override/"sample.m2w").write_bytes(data[:-1]+b'Y')
        self.assertEqual(trial.reply(QUERY.pack(b"GET3",9,0)+source)[16:16+len(data)],data[:-1]+b'Y')
        self.assertEqual(service.full,trial.full)
        with self.assertRaises(ValueError):
            Service(self.path,self.path/"missing")
        self.assertEqual(ask(0,8)[:4],b"PUT3")
        file.write_bytes(data[:-1])
        offer=package_offer(QUERY.pack(b"GET3",8,0)+source,service.package)
        digest=hashlib.sha256(data).hexdigest()
        self.assertIn("build="+digest[:12],offer)
        self.assertIn("stage=offered name=Test",offer)
        for stage in ("preview","transfer","session","idle"):
            raw=(f"PATCH_BUILD disc={source[:8].hex()} sha256={digest} source=sd "
                 f"stage={stage} session=4 name=Test")
            self.assertIn("last_offer=same",patch_line(raw,data))
            self.assertIn("last_offer=different",patch_line(raw,data[:-1]+b'Z'))
            self.assertIn("last_offer=uncompared",patch_line(raw))
            self.assertIn(f"stage={stage}",patch_line(raw))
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

    def test_redirect_feed(self):
        from debug_server import RedirectFeed, encode_redirects
        feed = RedirectFeed.__new__(RedirectFeed)
        row = b"172.17.18.2 146.185.135.179 9500\n"
        feed.data = encode_redirects(row + b"172.17.1.1 146.185.135.179 9500 udp\n")
        self.assertEqual(feed.data.hex(),"ac11120292b987b3251c06ac11010192b987b3251c11")
        for bad in (row+row, row[:-1], b"", row+b"x\n", row.replace(b"9500", b"0"),
                    row.replace(b"146.185.135.179",b"192.168.0.1")):
            with self.assertRaises(ValueError):
                encode_redirects(bad)
        key = bytes(range(32))
        msg = feed.reply(b"RUL1abcdefgh",key)
        self.assertEqual(msg[:12], b"RSP1abcdefgh")
        self.assertEqual(msg[12:-32],feed.data)
        self.assertEqual(msg[-32:],hmac.digest(key,msg[:-32],"sha256"))
        self.assertIsNone(feed.reply(b"RUL1",key))

    def test_loopback(self):
        ip = "127.0.0.1"
        import struct
        folder = self.path/"trial"
        folder.mkdir()
        source = bytes(range(32))
        pkg = (struct.pack("<4sIII32s32s48s", b"MWP1",4096,336,1,source,bytes(32),b"Log test")
               + struct.pack("<II",55,200)+bytes(200))
        (folder/"local.m2w").write_bytes(pkg)
        sha = hashlib.sha256(pkg).hexdigest()
        # Ask the OS for a free loopback port while a real server may be running.
        proc = subprocess.Popen([sys.executable, "-B", "-c",
            "import debug_server; debug_server.main(port=0)",
            "--bind", ip, "--pico", ip, "--patches", self.path, "--logs", self.path,
            "--package-dir",folder],
            cwd=ROOT, stdout=subprocess.PIPE, text=True)
        try:
            lines = [proc.stdout.readline() for _ in range(4)]
            self.assertTrue(all(lines), lines)
            listen = next(line for line in lines if line.startswith("Listening on "))
            port = int(listen.split()[2].rsplit(":",1)[1])
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
                sock.settimeout(2)
                addr = ip, port
                sock.sendto(b"M2W1 seq=1 ms=1 session=0\nSCAN test\n", addr)
                sock.sendto(QUERY.pack(b"GET3",7,0)+source,addr)
                self.assertEqual(sock.recv(1200)[16:16+len(pkg)],pkg)
                sock.sendto((f"M2W1 seq=2 ms=2 session=4\nPATCH_BUILD disc={source[:8].hex()} "
                             f"sha256={sha} source=server stage=session session=4 name=Log test\n").encode(),addr)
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
                log=next(self.path.glob("*.log")).read_text()
                for text in ("SCAN test","PACKAGE_SET mode=override","stage=offered name=Log test",
                             f"PATCH_BUILD build={sha[:12]}","stage=session session=4 last_offer=same"):
                    self.assertIn(text,log)
        finally:
            proc.terminate()
            proc.wait(timeout=4)
            proc.stdout.close()


if __name__ == "__main__":
    unittest.main()
