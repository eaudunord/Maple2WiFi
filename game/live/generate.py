from pathlib import Path
import hashlib, struct, zlib, sys
stock=Path(sys.argv[1]).read_bytes()
if hashlib.sha256(stock).hexdigest()!="d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b":
    raise ValueError("Wrong stock AFO")
symbols={n:int(v,16) for v,k,n in (line.split() for line in Path("symbols").read_text().splitlines())}
driver=Path("driver.bin").read_bytes()
if len(driver)>3980 or symbols[".miss"]!=0x8c2409c0: raise ValueError("layout")
game=bytearray(stock)
game[0x2306b8:0x23164c]=bytes(3988)
game[0x2306c0:0x2306c0+len(driver)]=driver
edits={0x1e4344:"_dte_open",0x1e4348:"_dte_close",0x1e434c:"_dte_event",
       0x1feb64:"_tick",0x1eaa84:"_probe",0x1fb598:"_identity"}
for offset,name in edits.items():
    struct.pack_into("<I",game,offset,symbols[name])
Path("live.ram").write_bytes(game)
with open("payload.h","w") as out:
    print(f"#define GAME_SIZE {len(game)}u\n#define STOCK_CRC {zlib.crc32(stock)}u\n#define RESULT_CRC {zlib.crc32(game)}u",file=out)
    print("static void install(unsigned char *game){",file=out)
    for o,n in [(i,4) for i in edits]+[(0x2306b8,3988)]:
        print("{static const unsigned char data[]={",file=out)
        for j in range(o,o+n,24):print(",".join(map(str,game[j:min(o+n,j+24)]))+",",file=out)
        print(f"}};memcpy(game+{o},data,{n});}}",file=out)
    print("}",file=out)
print(hashlib.sha256(game).hexdigest())
