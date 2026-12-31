# Maple timing audit

A game can boot and connect normally but miss button presses when the network gets busy. Check how long it waits for the controller bus. Compare a normal run with one where replies arrive late, then try the same actions on a Dreamcast.

Repeat this for each new game, disc revision and network program the game loads, and whenever you change transfer sizes or timing. Save the results with the build. List anything you couldn't test so the next person knows where to pick up.

## 1. Screen the disc

The compatibility survey includes `dma_audit` in the module details, JSON and CSV. The network trial CLI also saves a `.dma.json` file next to each package. It checks candidate executables, including browsers, and records the exact disc and package hashes. Data files may have executable extensions. The file count includes those candidates. The detailed module list retains the boot file and positive Maple findings.

To check a folder of packages, create a private JSON object mapping each package filename without its extension to the corresponding stock GDI path. For example, use `{"Example":"images/Example/disc.gdi"}`. Run these commands from the repository root.

```sh
python tools/maple_audit/catalog.py build/packages images.json build/catalog.json
python tests/test_maple_audit.py
```

The screen fingerprints the code at known SH-4 Maple starts and WinCE register-write calls. The offset named `after` is relative to the start of the file. For directly loaded modules at 0x8c010000, add that base to compare with a post-store PC. WinCE relocates its drivers and can use hardware triggers, so a sampled PC may be unrelated to the driver.

The scanner checks references to the Maple start register (MDST), short backward branches around reads, possible counters, nearby status register loads and writes immediately followed by a wait. Review those offsets in a disassembler. This is a bounded heuristic. It cannot resolve arbitrary register aliases, dynamically decompressed programs, shared event waits, or the meaning of a timer constant. Confirm that a flagged function is used by the patched path. Separate peripheral or development routines can live beside a conventional driver.

## 2. Compare a normal run with a delayed run

Use an offline, disposable Flycast setup with test saves, the interpreter, identical devices and no network output. Keep one fixed executable path and run sequentially. Avoid attaching the debugger at startup for WinCE if it stops on a handled exception.

The source overlay was tested against Flycast revision `36c975e39166df976581e4a5f68edc908a46c3d9`. It checks its insertion points and writes two test source files outside the emulator tree.

```sh
python tools/maple_audit/flycast_overlay.py path/to/flycast build/overlay
```

In a local Flycast test build, compile the generated `maple_if.cpp` and `sb.cpp` in place of the corresponding translation units under `core/hw/maple` and `core/hw/holly`. Add those original directories to the include path. Link each replacement exactly once. Keep the original emulator available for restoration. The overlay uses the SH-4 scheduler to defer publication of the DMA reply, clearing MDST and raising the completion interrupt. It does not sleep the CPU. With no log environment variable it adds no delay.

For a dedicated standalone test executable that boots a GDI supplied on its command line, the following helper runs a paired capture per title. The helper terminates its own Flycast process at the end of each sweep or after the timeout. Use a dedicated profile that can be discarded. Do not point it at personal saves. The helper checks disc identity and records hashes of the traces. Use a new logs directory or review any partial recording before retrying.

```sh
python tools/maple_audit/capture.py path/to/flycast build/catalog.json images.json build/logs
python tools/maple_audit/report.py build/catalog.json build/logs build/Timing
```

For an existing controlled harness, supply the following process environment variables instead. The report also accepts paired CSV files from that workflow. Verify the exact disc and settings before launch. Keep different captures in separate directories to avoid mixing runs.

| Variable | Meaning |
|---|---|
| M2W_DMA_LOG | Absolute path to a fresh CSV file. Use the package stem plus `.csv` for the sweep and `.control.csv` for the control. |
| M2W_DMA_CONTROL | Set to 1 to keep the added delay at zero for every window. Set to 0 for the sweep. |
| M2W_DMA_WARM | Number of video intervals with Maple activity before recording. Default 15. |
| M2W_DMA_WINDOW | Video intervals per step. Default 18. |

Each sweep adds 0, 250, 1000, 1800, 3300, 4400, 6000, 8000 and finally 0 microseconds to each normally scheduled list, on top of Flycast's stock time. This stresses even lists that a real patch might leave alone. It does not simulate a Pico endpoint, actual packet contents, DMA buffer capacity or peripheral electrical behavior. The CSV distinguishes submissions, completions, overlapping requests, aborts, condition and block commands, reads while busy, and reads with interrupts blocked or fully masked. A block command can target peripherals other than storage. Render counts are emulator activity indicators, not displayed frame rates.

Open `Timing.html` and expand a title. Review `Timing.json` for the per-window counters and file offsets. Missing or malformed captures give a nonzero exit status. Findings require review even when the reporting command succeeds. Multiple lists in one video interval can complete sequentially. A single busy read does not demonstrate a spin loop. Check the raw trace for repeated reads at the same PC, interval crossings, aborts, timer expiry, or reductions versus the control. The report highlights at least 32 reads per list, more than 5% fewer condition requests, or a render-count drop over 10% when the control contains at least 30 renders. These are investigation thresholds, not safe operating limits.

If startup pauses or changes modules, repeat both runs with `--warm 135` or another appropriate starting point. Use `--target Example` for a single game. Supply the second directory to the report with `--repeat`. For gameplay, repeat with matching inputs and a longer stable window. Confirm every delay was actually exercised. Intro, browser and gameplay drivers can differ.

## 3. Check the patch on hardware

- Verify list allocation and reply buffer ownership from the exact driver. Account for payload, padding, descriptor words, telemetry and retries. Check one word short, exactly enough space and a full list. A rejected insertion must leave the stock end marker intact.
- Check the worst case in both directions and the ordinary small-packet case. Check for missed polls, frame pacing, controller response, VMU display updates, audio and connection stability. Compare with stock at the same point.
- Test each secondary executable and return to gameplay. Record whether the debugger supplied a transition.
- On hardware use a spare VMU. Check a save, reload and data integrity during network activity. Repeat with other controllers and supported expansion slot combinations. Record the exact patch build, firmware, devices and observations.
- If timing regresses, first identify which list and path are responsible. Retest a smaller transfer or defer insertion during busy lists. Preserve normal polling cadence unless separately validated.
