"""Generate a private reset-routine test from a verified local AFO dump."""
import hashlib
from pathlib import Path
import sys

stock = Path(sys.argv[1]).read_bytes()
if hashlib.sha256(stock).hexdigest() != "d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b":
    raise SystemExit("Expected stock AFO US V1.000 1ST_READ.BIN")
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=False)
src = Path(__file__).resolve().parent
for name in ("CMakeLists.txt", "main.c", "window.S"):
    s = (src / name).read_text()
    if name == "window.S":
        leaf = stock[0x1fb0cc:0x1fb0e2]
        s = s[:s.index(".delay:")] + """.delay:
    mov #1,r4
    bsr .leaf
    nop
    bra .restore
    mov #0,r0
.balign 4
.leaf:
    .byte """ + ",".join(map(str, leaf)) + """
    .space 0x7c-(.-.leaf)
    .long _page+0x40000480
""" + s[s.index(".id:"):]
    if name == "main.c":
        s = (s.replace("0x5a,", "0xa4,")
             .replace("before+1", "before+(i==4?2:1)")
             .replace("7 exceptions", "8 exceptions")
             .replace("MMU test 01", "AFO leaf test"))
    (out / name).write_text(s)
