"""Exercise the setup menu offline in a temporary directory."""
from pathlib import Path
import struct
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import configure as cfg


def check(mode, address):
    name, target, marker, _ = cfg.MODES[mode]
    raw = (cfg.TEMPLATES / name).read_bytes()
    out = (cfg.DIST / target).read_bytes()
    flash = b"".join(out[i+32:i+288] for i in range(0, len(out), 512)
                     if struct.unpack_from("<I", out, i+28)[0] == 0xe48bff59)
    fields = struct.pack("33s65s16s", b"test-only", b"dummy-pass", address)
    assert flash.count(marker + fields) == 1
    restored = bytearray(out)
    for i in cfg.positions(raw, marker):
        restored[i] = 0
    assert restored == raw


def run(args, inputs):
    with patch.object(sys, "argv", ["configure.py", *args]), \
         patch("builtins.input", side_effect=inputs), \
         patch("getpass.getpass", return_value="dummy-pass"):
        cfg.main()


with tempfile.TemporaryDirectory() as folder:
    cfg.DIST = Path(folder) / "dist"
    run([], ["", "", "test-only"])
    check("direct", b"46.101.91.123")
    run([], ["2", "test-only", "192.0.2.1"])
    check("bridge", b"192.0.2.1")
    run(["bridge","--debug-host","192.0.2.21"], ["test-only","192.0.2.1"])
    bridge=(cfg.DIST/"PRIVATE-Bridge-Debug.uf2").read_bytes()
    assert bytes(bridge[i] for i in cfg.positions(bridge,b"MAPLE-DEBUG-01"+bytes(2),4))==bytes([192,0,2,21])
    run(["direct", "--network", "dhcp", "--dns", "192.0.2.2", "--reuse-wifi"], [])
    check("direct", b"192.0.2.2")
    run(["direct", "--network", "dhcp", "--afo-server", "192.0.2.12", "--reuse-wifi"], [])
    custom = (cfg.DIST / cfg.MODES["direct"][1]).read_bytes()
    assert bytes(custom[i] for i in cfg.positions(custom, b"MAPLE-AFO-IP-01\0", 4)) == bytes([192,0,2,12])
    def lan():
        data = (cfg.DIST / cfg.MODES["direct"][1]).read_bytes()
        return bytes(data[i] for i in cfg.positions(data, cfg.LAN_MARKER, cfg.LAN.size))

    assert lan() == bytes(13)
    run(["direct", "--network", "static", "--gateway", "192.0.2.1", "--reuse-wifi"], [])
    assert lan() == bytes([1,192,0,2,98,255,255,255,0,192,0,2,1])
    run(["direct", "--reuse-wifi"], ["1", "192.0.2.1", "", ""])
    assert lan() == bytes([1,192,0,2,98,255,255,255,0,192,0,2,1])
    run(["direct", "--network", "static", "--gateway", "192.0.2.129", "--netmask", "25",
         "--ip", "192.0.2.200", "--reuse-wifi"], [])
    assert lan() == bytes([1,192,0,2,200,255,255,255,128,192,0,2,129])
    for bad in ("192.0.2.0", "192.0.2.1", "192.0.2.255", "198.51.100.2"):
        try:
            run(["direct", "--network", "static", "--gateway", "192.0.2.1",
                 "--ip", bad, "--netmask", "24", "--reuse-wifi"], [])
        except ValueError:
            continue
        raise AssertionError("Invalid static IP accepted")
    run(["direct", "--reuse-wifi"], ["2"])
    assert lan()==bytes([2])+bytes(12)
    run(["direct", "--network", "static", "--gateway", "192.0.2.1",
         "--debug-host", "192.0.2.21", "--reuse-wifi"], [])
    debug = (cfg.DIST / "PRIVATE-Direct-Debug.uf2").read_bytes()
    loc = cfg.positions(debug, b"MAPLE-DEBUG-01" + bytes(2), 4)
    assert bytes(debug[i] for i in loc) == bytes([192, 0, 2, 21])
    assert bytes(custom[i] for i in loc) == bytes(4)
    for mode, (_, name, _, _) in cfg.MODES.items():
        for wrong in cfg.DIST.glob("*.uf2"):
            try:
                cfg.prepare(mode, wrong)
            except ValueError:
                continue
            raise AssertionError("Accepted a nonblank or mismatched template")
print("Both templates, configuration fields and private outputs verified")
