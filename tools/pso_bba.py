"""Read-only PSO Ver. 2 driver survey for gameplay memory starting at 0x8c010000.

These fingerprints identify driver code for investigation only. They do not
identify a disc, approve a patch, or validate free space.
"""
import argparse
import json
import struct
from pathlib import Path
from zlib import crc32

BASE = 0x8C010000
# Region, dispatcher offset, adapter query call site, query sequence CRC
LAYOUTS = (
    ("PAL", 0x3B89F0, 0x25746, 0x53AF1AC3),
    ("US", 0x3C5930, 0x25746, 0x52A109DA),
    ("JP", 0x3C2F70, 0x258EA, 0x53AF1AC3),
)
# Name, offset from dispatcher, CRC of first 32 bytes
DRIVER = (
    ("open", 0x6144, 0x983A6355),
    ("describe", 0x6276, 0x5C283574),
    ("bind", 0x6294, 0xFB315BCB),
    ("unbind", 0x62DE, 0x5CEC8598),
    ("transmit", 0x62FC, 0xDEC93E68),
    ("close", 0x61E2, 0x7A637EFD),
    ("mac", 0x644E, 0x1976A8D5),
)


def survey(data):
    def matches(offset, size, checksum):
        return (0 <= offset <= len(data) - size
                and crc32(data[offset:offset + size]) == checksum)

    def literal(pc):
        # SH-4 MOV.L @(disp,PC),Rn in the verified query sequence.
        offset = ((pc + 4) & ~3) + 4 * data[pc]
        return struct.unpack_from("<I", data, offset)[0]

    results = []
    for region, start, site, checksum in LAYOUTS:
        if not (matches(start, 0x1BC, 0x9A7D5F84)
                and matches(site, 22, checksum)
                and matches(start + 0x670E, 64, 0x40F85C99)
                and matches(start + 0x6770, 180, 0x0F3EA5EB)):
            continue
        table, selector, *functions = struct.unpack_from("<9I", data, start + 0x1BC)
        query = literal(site)
        if (selector != literal(site + 14) or not matches(query - BASE, 42, 0xB335C5D6)
                or not BASE <= table <= 0x8D000000 - 44 or table % 4
                or not BASE <= selector <= 0x8D000000 - 4 or selector % 4):
            continue
        if any(addr != BASE + start + delta or not matches(addr - BASE, 32, crc)
               for addr, (_, delta, crc) in zip(functions, DRIVER)):
            continue
        results.append(dict(layout=region, query_site=hex(BASE + site),
                            query=hex(query), selector=hex(selector),
                            dispatch=hex(BASE + start), live_table=hex(table),
                            receive=hex(BASE + start + 0x670E),
                            entries={entry[0]: hex(addr)
                                     for entry, addr in zip(DRIVER, functions)}))
    return results[0] if len(results) == 1 else None


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gameplay", type=Path)
    result = survey(parser.parse_args().gameplay.read_bytes())
    if result is None:
        parser.error("No unique known gameplay driver layout")
    print(json.dumps(result, indent=2))
