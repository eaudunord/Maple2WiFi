"""Build in an empty private directory, outside the repository."""
from pathlib import Path
from subprocess import run
import sys

here=Path(__file__).resolve().parent
stock=Path(sys.argv[1]).resolve()
toolchain=Path(sys.argv[2]).resolve()
if Path.cwd()==here or Path("maple.c").exists():
    raise SystemExit("Use an empty scratch directory")

def call(*args, **kw):
    run(args, check=True, **kw)

# Keep both rings power-of-two and bound all wrap and credit calculations.
s=(here.parent/"maple.c").read_text()
for old,new,count in (("512","256",3),("511","255",4)):
    if s.count(old)!=count:
        raise ValueError("Review Maple queue layout")
    s=s.replace(old,new)
Path("maple.c").write_text(s)
call("sh-elf-gcc","-m4-single-only","-ml","-Os","-ffreestanding","-fno-builtin",
     "-DM2W_SHARED","-c","maple.c",here/"live.c",here/"trap.S")
call("sh-elf-ld","-m","shlelf","--defsym=driver_start=0x8c2406c0",
     "--defsym=driver_end=0x8c24164c","--defsym=_katana_timer=0xc20b5fc",
     "--defsym=_maple_context=0xccc998c","-T",here/"live.ld",
     "-o","live.elf","trap.o","live.o","maple.o")
with open("symbols","w") as out:
    call("sh-elf-nm","-n","live.elf",stdout=out)
call("sh-elf-objcopy","-O","binary","live.elf","driver.bin")
call(sys.executable,here/"generate.py",stock)
call(sys.executable,here/"loader.py")
call("cmake","-G","Ninja","-S","kos-src","-B","kosbuild",
     "-DCMAKE_TOOLCHAIN_FILE="+str(toolchain))
call("cmake","--build","kosbuild")
