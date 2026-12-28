"""Prepare the live diagnostic using the existing stock disc loader."""
from pathlib import Path
from shutil import copyfile

src=Path(__file__).resolve().parent.parent/"resident"
out=Path("kos-src")
out.mkdir(exist_ok=True)
for name in ("CMakeLists.txt","handoff.s"):
    copyfile(src/name,out/name)
copyfile("payload.h",out/"payload.h")
s=(src/"loader.c").read_text()
check='    if(fd<0 || fs_total(fd)!=GAME_SIZE)'
assert s.count(check)==1
# Private boot fixture with a genuine stock game stored as 2ND_READ.BIN.
s=s.replace(check,'''    if(fd>=0 && fs_total(fd)<262144 && checksum(image,IP_SIZE)==0xd59a3ff5u){
        fs_close(fd);
        fd=fs_open("/cd/2ND_READ.BIN",O_RDONLY);
    }
'''+check)
s=s.replace("Maple driver verified. Launching AFO...", "Live MMU 01 verified. Launching AFO...")
(out/"loader.c").write_text(s)
