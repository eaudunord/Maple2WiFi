# Dreamcast compatibility scanner

Use this tool to see whether a game shares modem or controller code with the US release of Quake III Arena v0.800. It reads your files without changing them. You'll need your own copy of the reference game and Python 3.9 or later.

A match gives you a place to start looking. To check what happens when the game opens a browser or loads a second program, [try the installer without writing a patch](LIBRARIES.md).

## Scan your game

From the repository root, scan a disc or a set of extracted executables. Replace the example file names with your own. On Windows use `py -3` instead of `python3`.

```sh
python3 tools/compat_scan.py --reference quake.gdi game.gdi --out build/survey
python3 tools/compat_scan.py --reference Q3_USA.BIN game.gdi --dcp game.dcp
python3 tools/compat_scan.py --reference Q3_USA.BIN DAYNET.BIN MAIN.BIN --evidence previous/results.json
python3 tests/test_compat_scan.py
```

Open `index.html` in a browser. Expand each module for details. CSV and JSON reports contain identical findings. All offsets are file-relative. A live loader still needs the runtime load address, the actual caller, callback ABI, timer, Maple context, cache aliases and storage ownership for that precise revision.

## Input and reuse

- Input can be a GDI with an ISO9660 high-density session at LBA 45000 and 2048 or 2352 byte sectors, or a single unpacked binary. Use extracted files for unsupported formats. The scanner does not decrypt or unpack modules.
- The default GDI search examines BIN, DLL, EXE, OVL, JPN and SEA members of 16 KiB to 32 MiB. It skips bootsector/IP.BIN. Content and file type still need review.
- `--dcp` narrows one GDI search to executable names in a ZIP-format patch. It does not apply deltas or establish that the file versions match. Supply the executable name explicitly for whole-track deltas.
- `--manifest` reads a JSON list of jobs. Each needs a title and source file. Optional modules map disc paths to roles. Other fields such as family, notes and session are supplied annotations. Relative paths are resolved from the current directory. Keep personal manifests and logs private.
- `--evidence` attaches annotations from earlier results by exact SHA-256, keeping every matching title. Shared browser binaries can appear in several games. Annotations describe earlier work and do not influence classification.
- Reruns read and hash each module and reuse the local cache only when both scanner version and hash agree. Use `--fresh` to ignore the cache. Use a separate output directory to retain an earlier run.

```json
[
  {
    "title": "Daytona USA",
    "source": "daytona.gdi",
    "modules": {"DAYNET.BIN": "Game", "2_DP.BIN": "Browser"},
    "notes": "Review the two modules independently."
  }
]
```

## Reading the results

Expand a module and look for `dma_audit`. Check whether the game waits in a loop, turns off interrupts or starts another controller transfer. Do this before adding work to its DMA list. The [timing guide](maple_audit/README.md) explains how to repeat the check in Flycast and on hardware.

The scanner checks exact even-aligned prefixes of 110, 46, 32 and 68 bytes for Open, Close, SetEvent and Maple finalization, plus a 3,988-byte modem block. It counts up to 32 matches per signature. It searches for a unique aligned contiguous pointer triplet using the two known image bases 0x8c010000 and 0x0c010000. Layout compares the offsets of the three Maple pointer literals relative to the routine against the two existing drivers. It does not infer a safe call site. G2 and SCIF literal counts are secondary clues only.

| Result | Interpretation |
| --- | --- |
| Existing port | Exact stock input hash for the Quake III or AFO patch. Check the game-specific hardware status. |
| Full signature | All four routines, pointer triplet and data block matched uniquely. Check layout independently. |
| Storage review | Routines and pointer triplet matched, but the exact data block was missing or ambiguous. |
| DTE only | All three DTE routines matched uniquely. The pointer table or Maple routine needs investigation. |
| Partial | Some DTE prefix evidence, including ambiguous hits. |
| No DTE match | This reference did not identify the library. Other transports, OS images and packaged executables need different methods. |
| Unavailable | Source, directory or requested member could not be read. The process returns a nonzero status. |

For an eventual whitelist, use the exact executable hash, module path and disc identity. Check every preimage again at runtime. Never install based on a product ID or static match alone.
