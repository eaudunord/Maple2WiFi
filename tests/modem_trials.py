"""Compile isolated SH-4 modem tests for a Flycast preboot debug session.

Run python tests/modem_trials.py OUTPUT_DIRECTORY with sh-elf tools on PATH.
Only use run() while stopped at the idle preboot point of rally_flow.
All addresses in these tests belong to the disposable emulator fixture.
"""
from pathlib import Path
import argparse
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
RUNTIME = HERE.parent / "game" / "runtime"
CASES = {
    "test_ce": 0,
    "test_ce_disc": 0,
    "test_modem_timer": 0,
    "test_vc_latency": 0,
    "test_ce_wdm": 0,
    "test_ce_wdm_ack": 0,
    "test_ce_latency": 0x101,
    "test_ce_latency_ack": 0,
    "test_ce_burst_ack": 0,
    "test_ce_wide_ack": 0,
    "test_ce_fallback_ack": 0,
}


def build(directory):
    directory.mkdir(parents=True, exist_ok=True)
    for case in CASES:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            profile = "#define WRITE_IAT 0x8c7ff000\n#define LIST 35\n"
            sources = [HERE / (case.removesuffix("_ack") + ".c")]
            if case == "test_ce_disc":
                (path / "disc_rules.h").write_text(
                    "static const Edit edits[]={{101,128,2,{"
                    + ",".join(map(str, range(1,25))) + "},{9,8}}};")
            if case.endswith("_ack"):
                profile += ("#define ACK_IAT 0x8c7ff004\n#define ACK_PR _trial_return\n"
                            "#define SUBMIT_PR 0\n#define CE_FIXTURE 1\n")
                sources.extend([RUNTIME / "ce_calls.S", HERE / "ce_ack.S"])
            (path / "ce_profile.h").write_text(profile)
            subprocess.run(["sh-elf-gcc", "-ml", "-m4-single-only", "-Os",
                            "-ffreestanding", "-nostdlib", "-DSH4_TRIAL", "-I.",
                            "-Wl,-T," + str(HERE / "ce_trial.ld"), *sources,
                            "-lc", "-lgcc", "-o", "trial.elf"], cwd=tmp, check=True)
            subprocess.run(["sh-elf-objcopy", "-O", "binary", "trial.elf",
                            directory.resolve() / (case + ".bin")], cwd=tmp, check=True)


def run(g, go, directory):
    from flycast_trials import send, jump
    if not 0x8c008000 <= g.pc() < 0x8c010000:
        raise RuntimeError("Expected idle preboot")
    for case, expected in CASES.items():
        code = (Path(directory) / (case + ".bin")).read_bytes()
        if not 0 < len(code) < 65536:
            raise ValueError(case)
        send(g, 0x8c7ffffc, b"\xff"*4 + code.ljust(65536, b"\0"))
        jump(g, 0x8c800000)
        go(.5)
        value = int.from_bytes(g.read(0x8c7ffffc, 4), "little")
        if value != 0xce000000 + expected:
            raise RuntimeError(f"{case} result {value:#x}")
        print(case, hex(value))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    build(parser.parse_args().directory)
