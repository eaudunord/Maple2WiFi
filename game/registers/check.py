"""Read a stopped Flycast guest with the local harness's read(address, length)."""
from pathlib import Path
import struct


def check(read, symbols="symbols"):
    sy = {n: int(a, 16) for a, _, n in
          (line.split() for line in Path(symbols).read_text().splitlines() if line.strip())}
    trace = struct.unpack("<34I", read(sy["_trace"], 136))
    print("ticks, IDs, reads, writes", *trace[:4])
    if (trace[0] < 100 or trace[1] < 2 or trace[6] != 3 or trace[9] != 1
            or any(trace[10:16]) or any(trace[30:32])):
        raise ValueError(f"Boot, fault or overflow check failed {trace}")
    if "_response" in sy:
        data = read(sy["_response"], trace[20])
        if "_probe_result" in sy:
            before, w0, w1, ctl, value, after = struct.unpack(
                "<6I", read(sy["_probe_result"], 24))
            if "_dsp_flags" not in sy:
                if not (w0 == w1 and ctl & 128 and b"0000051E" in data):
                    raise ValueError("Control did not reproduce the DSP timeout")
                print("Unprotected DSP timeout reproduced")
                return
            flags = int.from_bytes(read(sy["_dsp_flags"], 4), "little")
            if before or after or w1 <= w0 or ctl & 128 or value != 0x5a or flags != 48:
                raise ValueError(f"DSP round trip failed {before=} {w0=} {w1=} {ctl=} {value=} {after=} {flags=}")
            print("Outside-window DSP write and readback passed")
        queue = read(sy["_tx"], 271)
        if (trace[18] or trace[27] != 3 or b"CONNECT 19200\r\n" not in data
                or not data.endswith(b"~RX\x00\xff}~" + bytes(reversed(range(256))))
                or queue != struct.pack("<II", 0, 263) + b"~TX\x00\xff}~" + bytes(range(256))):
            raise ValueError(f"Check bench timing and serial data {data!r} {queue.hex()}")
        if "_progress" in sy:
            beat = int.from_bytes(read(sy["_beat"], 4), "little")
            stage = int.from_bytes(read(sy["_progress"], 4), "little")
            if beat < 100 or stage != 7:
                raise ValueError(f"Monitor checks failed {beat=} {stage=}")
            print("Monitor timer and dial marker passed")
        print("Native CONNECT and binary markers passed")
    else:
        print("Boot check passed")
