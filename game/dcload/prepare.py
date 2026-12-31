"""Overlay Maple2WiFi on a clean dcload-ip 2.0.3 export. Never edit the installed SDK."""
import argparse
import io
from pathlib import Path
import shutil
import struct
import subprocess
import zipfile

REV = "a78576cde53220887f38bba68143265b2c66f5a5"
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def prepare(upstream, out, passthrough=False):
    if out.exists() and not (out / ".m2w-export").exists():
        raise ValueError("Use a new output directory")
    source = subprocess.check_output(["git", "-C", upstream, "archive", "--format=zip",
                                      REV, "Makefile.cfg", "Makefile.hostdetect", "COPYING",
                                      "README.md", "target-src", "target-inc"])
    with zipfile.ZipFile(io.BytesIO(source)) as z:
        z.extractall(out)
    (out / ".m2w-export").write_text(REV)
    dc = out / "target-src/dcload"
    shutil.copyfile(ROOT / "sdk/include/m2w_bulk.h", dc / "m2w_bulk.h")
    for name in ("maple_net.c", "transfer.h"):
        shutil.copyfile(HERE / name, dc / name)
    for name in ("digest.h", "loader_unpack.h"):
        shutil.copyfile(ROOT / "game/shared" / name, dc / name)
    shutil.copyfile(ROOT / "firmware/loader_wire.h", out / "loader_wire.h")

    def change(name, old, new):
        path = dc / name
        text = path.read_text(encoding="utf8")
        if text.count(old) != 1:
            raise ValueError((name, old))
        path.write_bytes(text.replace(old, new).encode())

    if not passthrough:
        import sys
        sys.path.insert(0, str(ROOT / "game/shared"))
        from ui_fonts import splash
        (dc / "splash.h").write_text("static const unsigned char splash[]={" +
                                     ",".join(map(str, splash())) + "};\n")
    if passthrough:
        change("maple_net.c", "#include \"adapter.h\"", "#define M2W_PASSTHROUGH 1\n#include \"adapter.h\"")
        # Main can be entered again after an application exits. The adapter
        # has already cleared video, so never reuse the previous boot flag.
        change("dcload.c", "\trunning = 0;", "\trunning = 0;\n\tbooted = 0;")
        change("commands.c", "\tbin_info.map[index] = 1;", """\tif (!bin_info.map[index]) {
                extern void m2w_progress(unsigned int);
                m2w_progress(cmd_size);
        }
        bin_info.map[index] = 1;""")
        # DBIN requests missing blocks until the received bitmap is full.
        change("commands.c", '\t\tdisp_status("idle...");\n\t}\n}\n\nvoid cmd_sendbinq',
               '\t\tif (i == map_index_verify) disp_status("Upload complete");\n\t}\n}\n\nvoid cmd_sendbinq')
    change("loader_unpack.h", "../../firmware/loader_wire.h", "../../loader_wire.h")
    change("Makefile", "rtl8139.o lan_adapter.o", "maple_net.o")
    # Select the Maple-only variant without probing expansion hardware.
    change("adapter.c", "int adapter_detect() {", """extern adapter_t adapter_m2w;
int adapter_detect() {
    bb = &adapter_m2w;
    escape_loop = 0;
    return bb->init();
}
#if 0
int original_detect() {""")
    with (dc / "adapter.c").open("a") as f:
        f.write("\n#endif\n")
    change("dcload.c", "\tset_ip_from_file();", "\t/* Maple2WiFi supplies the game address. */")
    change("dcload.c", "\tif (adapter_detect() < 0)", "\tmaple_init();\n\tif (adapter_detect() < 0)")
    # Uncached DMA writes avoid alignment assumptions for arbitrary Maple payloads.
    p = dc / "maple.c"
    text = p.read_text()
    a = text.index("  if(datalen > 0)")
    b = text.index("  /* Frame is finished", a)
    p.write_bytes((text[:a] + """  for(int i=0; i<datalen; ++i)
    ((volatile unsigned int*)sendbuf)[i] = ((unsigned int*)data)[i];

""" + text[b:]).encode())
    change("net.c", "dhcp_pkt_t *udp_pkt_data = (dhcp_pkt_t*)udp->data;", """extern int m2w_accept(const unsigned char *, unsigned, unsigned);
    if(!m2w_accept(udp->data, udp_data_length, ntohs(udp->src)))return;
    dhcp_pkt_t *udp_pkt_data = (dhcp_pkt_t*)udp->data;""")
    # Close the one-shot Maple connection before entering the uploaded program.
    change("commands.c", "\t\trunning = 1;", """        extern void m2w_finish_upload(void);
        m2w_finish_upload();
        running = 1;""")


def pack(out, stage, release):
    if "#define M2W_PASSTHROUGH 1" in (out / "target-src/dcload/maple_net.c").read_text():
        raise ValueError("Pack game images from a game bootstrap build")
    image = stage.read_bytes()
    tag = b"M2WMODE1" + bytes(4)
    off = image.find(tag)
    if image.count(tag) != 1 or off % 4 or len(image) % 4 or not 1024 <= len(image) <= 1048576:
        raise ValueError("Unexpected stage 2 format")
    loader = (out / "target-src/1st_read/loader.bin").read_bytes()
    if len(loader) > 32768 or not 0 < release <= 0xffffffff:
        raise ValueError("Invalid bootstrap size or version")
    for retail, name in enumerate(("menu", "retail")):
        dest = out / name
        dest.mkdir(exist_ok=True)
        header = struct.pack("<4I", len(image), off, release, retail)
        (dest / "M2W.BIN").write_bytes(loader.ljust(32768, b"\0") + header + image)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--upstream", type=Path)
    mode.add_argument("--stage", type=Path)
    parser.add_argument("--release", type=int, default=5)
    parser.add_argument("--passthrough", action="store_true", help="Build standalone dcload in a separate output directory")
    args = parser.parse_args()
    if args.passthrough and not args.upstream:
        parser.error("--passthrough requires --upstream")
    if args.upstream:
        prepare(args.upstream, args.out, args.passthrough)
    else:
        pack(args.out, args.stage, args.release)
