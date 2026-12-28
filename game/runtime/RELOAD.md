# Reapplying edits when a game loads another executable

Experimental work by ChatGPT 6.3 Astra. Keep the regular hardware catalog and any working per-game bundle available. This code runs in the existing MRL1 developer package path. The new resident is opt-in and has no automatic registration or firmware dependency beyond that path.

## Choosing a network path

For new ports, prefer a game’s native broadband adapter path whenever it supports one. Check gameplay and each browser independently. Record the reason for using modem emulation when broadband is available, such as a required VPN route only implemented over PPP. A positive modem signature alone does not select the preferred route. This experimental builder currently detects modem interfaces only.

PSO Ver. 2 requires separate review. Its bootstrap and gameplay use low RAM, so the usual 16 KiB resident is unsafe. Preserve any regional Ultimate map payload at IP offsets 0x150 through 0x1B9 inclusive and the corresponding gameplay tables. A US DreamKey match describes the browser only. The [PAL diagnostic](pso/README.md) uses a temporary handoff and installs the driver into the gameplay image.

## Expansion slot requirement

Every Maple2WiFi networking patch must work after a cold start with a modem, broadband adapter, LAN adapter or empty expansion bay. This includes boot and intro programs, gameplay, browsers, connection utilities, disc loaders and returns to earlier executables. Native hardware must never be needed to pass a menu check or perform a reset. Verify that each connection actually reaches the Pico. A successful connection through an installed BBA could mask a missing hook.

The modem builder inventories PC-relative P1/P2 references to the modem aperture in recognized Katana modules. It handles the two-call ID helper independently of DTE detection. It also redirects the known model and reset pair in embedded and external low-memory launchers. The external loader must match its whole-image CRC before these pointers are changed. The DreamKey return check validates the substituted pointers and the original bytes on either side. Raw file edits without networking leave modem detection alone.

An unknown referenced modem literal in a recognized launcher blocks export. A static pass cannot establish whether code uses computed addresses, P0 addresses, another bus interface, an unrecognized executable or a different path through the original driver. Keep emulator smoke checks separate from hardware results. The same hardware requirement applies to the legacy catalog and broadband routes even though their builders differ.

## What is reusable

The host finds library code and its callers on a trusted local GDI. It emits one resident for that disc, with a directory of executable identities and writes. There are no product-ID branches in the resident. A developer can supply same-size edited executables in a directory. Each time the same original is loaded through a recognized handoff, the resident applies its edits again. The developer supplies the original relative filenames. The builder derives addresses and detects supported launch mechanisms.

Three independent questions determine how far this gets.

1. Can the loader enter the first executable safely? The experiment requires a particular Katana startup sequence with the entry pointer at byte 44. P1 and a narrower standalone P0 modem layout are recognized.
2. Can the current program hand the next file to the resident? GINSU, the Sega low-memory launcher and the DreamKey return path are separate mechanisms. A recognized browser file alone cannot establish how a game launches it.
3. Does a modem module use a known interface? DTE Open, Close, event handler, timer, Maple list finalizer, identity routines and reset accesses are checked separately. Matching DTE code alone is insufficient. Select the event convention after reviewing the caller.

## Inspect and build

Run from the repository root with Python 3. The inspection command reads the disc and prints candidates without compiling or writing anything.

```text
python game/runtime/reload.py game.gdi --inspect
```

To compile, put sh-elf-gcc, sh-elf-nm, sh-elf-size and sh-elf-objcopy on PATH. Choose one build command. Write into an isolated working directory, away from live server packages. Use a private manifest to retain the exact preimages, source hashes, addresses, linker symbols and payload digest.

```text
python game/runtime/reload.py game.gdi probe.m2w --files edited --manifest probe.json
python game/runtime/reload.py game.gdi probe.m2w --modem --manifest probe.json
python game/runtime/reload.py game.gdi probe.m2w --modem --events --manifest probe.json
python game/runtime/reload.py game.gdi probe.m2w --modem --events --dreamkey-return --manifest probe.json
```

- **Edited files** go under their original paths, such as `edited/2_DP.BIN`. Include only modified files. The builder calculates runs of changed bytes. It rejects resizing, unsupported paths, changes to startup or protected launch sites, overlapping writes, conflicting edits to identical executable copies and combined data and modem writes to a single module. Build success still requires a launch test. The GUI patcher continues to use its existing export rules.
- **Modem** uses the existing flow-controlled transport and the game's list cadence. The experiment has no extra Maple polling, new interrupt vector or MMU trap. Network profiles reset callbacks and queues on rebinding and retain the session sequence. The previous game's active connection must be closed before a transition. The resident cannot guarantee final delivery of a close operation when a game abandons its timer.
- **Events** supplies the supported event mask and initial line status at Open and reports carrier after CONNECT. It applies to non-DreamKey profiles. DreamKey has a separate ring reset, event and parser-return contract. Several games with identical DTE code use different caller conventions. This switch is an explicit experiment, never a statement that dialing works.
- **DreamKey return** is a narrow opt-in for a verified command 3 caller and one SG_DPLDR layout. It retains the normal confirmation and lookup. It checks the already armed launcher, immutable regions and transfer buffer, allows the GD busy counter to vary and reuses the launcher to reload the primary. Other commands and unexpected state continue to the original BIOS service. The global vector is untouched. A missing MAIGO file alone is no reason to enable this option.

The SH linker may warn about a read/write/execute segment. The resident uses a single flat RAM image containing both instructions and writable state. Review the manifest before launching. The builder checks the preimages again, resolves resident symbols and records each resulting module hash.

The standard package path is described in [Developer packages](PACKAGES.md). A native MRL1 bundle executes code. Only use builds from a trusted source. Avoid sharing manifests, copyrighted data, provisioning files and device logs. Do not put two packages with the same source identity on a server. Launching a developer package replaces the normal choice for that boot. The US Unreal Tournament networking package includes the SCIF RGB cable fix automatically on every binding of its verified bootstrap. Use `python game/runtime/reload.py stock.gdi UnrealTournament.m2w --ut-bba` for US gameplay. Select Broadband in game. The package installs NexGenDcLan and leaves the modem table alone. The old `--modem` command for this bootstrap also builds broadband. Browser modem support is excluded. RGB-only remains a separate legacy option.

## Execution and memory

The package binds the 32 KiB IP region and stock primary to a SHA-256 digest. It carries a separate SHA-256 of the payload. The loader stages the package in the existing 16 KiB window from `0x8c004000` up to `0x8c008000` exclusive. The first entry restores the original startup literal before calculating the stock checksum. The stock stack floor stays unchanged. The linker checks the entire footprint including queues, DMA storage, tables and sparse edits. There is no extra resident copy of a complete executable. Sparse replacement bytes still occupy RAM for the life of the resident. A larger SD card does not increase this budget.

GINSU runs the check on the staged image before the stock transfer. The loader program, its computed address, source extent and rounded sector count are checked. A different path hooks an identified disc reader or the final jump into a 14,856-byte low-memory launcher. A read destination must remain the original address. When a validated launcher has loaded a module, the final jump passes through the resident. This path uses the largest profiled size as its read bound because the entry lacks an independent byte count.

Some programs load one launcher from disc and execute a second copy embedded inside the current program. The builder checks the SHA-256 of the entire 14,856-byte embedded copy and requires one recognized reference before installing its final jump. An unknown copy is skipped. Other launch paths can still work. Daytona USA uses the embedded path to enter DAYNET.

The US Daytona DreamKey browser uses a shared literal at offset `0x51e10` for both the MAIGO read destination and the later call. The reload builder leaves that literal intact. It checks the root MAIGO image, exit code, reference distances and original reader signature before redirecting the private reader at `0x51e14` through `after_read`. A successful read still needs a matching launcher CRC before the resident arms its final jump. The normal build uses `--modem --events`. This path does not require ChuChu's `--dreamkey-return` option.

For an offline US v1.004 regression, boot the matching resident and check the four bindings in order. Invoke the browser launcher at 0x8c01c688, browser exit at 0x8c061d6e and network launcher at 0x8c0482c4 from a running game thread, waiting for each module to initialize. Expect 1ST_READ, 2_DP, 1ST_READ and DAYNET. Check the browser entry launcher CRC 0x0c2470a3 and return launcher CRC 0x0ced9986, zero binding misses and advancing Maple callbacks in DAYNET. These debugger entry points are specific to the verified image.

At each recognized handoff the resident filters on the first 256 bytes, then checks the full candidate CRC32 and the complete write range list before committing. A miss or ambiguity leaves the target unchanged. CRC32 guards against accidental mismatch on trusted media. It provides no authentication. An unrecognized loader or module can end the chain, including all subsequent edits. These are whole-program transitions. Arbitrary GD reads, textures, archives, movies, shared data files, partial overlays, WinCE and BIOS restarts remain outside the reload design. [WinCE OS packages](WINCE.md) use a separate path. DCLOAD, multi-disc state and other users of the low window can conflict.

## Reproducing the checks

Run `python tests/test_reload.py`. Set `M2W_TEST_GDI` to a local candidate for additional signature and mutation checks. The optional compiler test uses synthetic data. In an isolated interpreter session, pass the existing Flycast Debug object to `reload_trial.Trial(g, package, manifest)`. Install at IP bootstrap with `install(go)` or `install(go, bios=True)` for a full BIOS. A missed bootstrap aborts the trial. Resume into each executable and call `verify(name, bindings)` after initialization. The helper checks the selected profile, actual RAM writes, code integrity, an unused-memory guard and Maple callbacks for modem modules. The GINSU rejection test uses `reject_staged(until, module, offset)` in a fresh trial. Stop the emulator after that test. It deliberately changes simulated RAM.

The 16 report words record magic, attempts, active module index, path, source, bound, prefix CRC, full CRC, misses, successful bindings, transfer code, launcher CRC, launcher arms, Maple callbacks, Open calls and modem kind. Paths 1, 2 and 3 mean initial entry, GINSU and low launcher. Counts for callbacks and opens restart for each bound module.

## Evidence and limits

An earlier survey of 85 local GDI images found 20 with at least one candidate modem module. Sixteen passed the startup and build checks, covering 21 modem modules. This includes two Quake III images and several browser-only matches. All 16 passed linked write replay and host package transfer tests. The resident occupied 4,364 to 5,324 bytes including zero-initialized storage. These counts measure static coverage on this sample.

Flycast tests injected the same resident bytes into RAM at IP bootstrap. They checked module identities, installed writes, resident code, unused low RAM and Maple callbacks. They bypassed the actual OpenMenu to Pico transfer. The table gives the source digest prefix used as the SD filename stem. These are historical tests on earlier builds.

| Disc | Prefix | Bytes | Verified transitions or startup |
| --- | --- | ---: | --- |
| ChuChu Rocket US | A6EB61E0 | 5,292 | Two controller-driven Homepage and DreamKey L-menu return cycles. Five bindings, zero misses. |
| Power Smash JP | 113EA59D | 4,844 | Game to Dream Passport and back. Three bindings, zero misses. |
| Unreal Tournament US | 10BA0712 | 5,324 | Bootstrap to UTDC, PlanetWeb, bootstrap, UTDC and account browser. Six bindings, zero misses. PlanetWeb called Open. |
| Daytona USA US | DF595930 | 5,228 | The standalone launcher probe passed with BBA emulation. The debugger invoked the menu check and DAYNET launcher separately. The earlier build also reached the browser. |
| Quake III Arena v0.800 | E2972C01 | 4,620 | Bootstrap through INTRO to Q3_USA. |
| Alien Front Online US | 54900696 | 4,396 | Standalone P0 helper. Seven writes and 709 callbacks. |
| Bomberman Online | 15E2B234 | 4,812 | Primary startup only. |
| Vanishing Point | 9DEF3099 | 4,364 | Primary startup only. |

The UT modem results in both tables are historical. For Quake III and Alien Front Online use only the modem option. Add `--events` for the remaining five. For ChuChu also add `--dreamkey-return`. Match the original image before comparing counts.

The debugger invoked selected stock launch routines for Power Smash, UT and Daytona. These tests do not establish that the controller menus reach every path. In a separate UT test a one-byte change in a staged executable caused one miss. A byte-for-byte comparison confirmed the hook left the altered image intact. Separate sparse-edit probes exercised Power Smash and UT reloads with one-byte data changes. The tests did not attempt a live dial or PPP session.

## Slot regression results for the experimental MRL1 modem packages

Nine host tests per disc passed on the eight source images above. Before the shared DTR and storage revision, each of the following checkpoints passed in Flycast Debug twice, with BBA emulation on and off. These runs injected the resident at bootstrap and verified RAM writes and Maple callbacks. Both settings use a virtual modem on the Maple path. The BBA test checks coexistence with a BBA in the expansion bay.

| Game | Resident bytes | Checkpoint |
| --- | ---: | --- |
| Alien Front Online | 4,396 | Primary startup |
| Bomberman Online | 4,972 | Primary startup. Both FM utility plans checked offline only |
| ChuChu Rocket | 5,420 | Primary startup. Repeat browser return testing on hardware |
| Daytona USA | 5,292 | Menu probe returned 1 and DAYNET bound after debugger launch |
| Power Smash | 4,908 | Game, Dream Passport, game through stock launch functions invoked by debugger |
| Quake III Arena | 4,620 | Intro to Q3_USA after skipping the intro |
| Unreal Tournament | 5,388 | Bootstrap to UTDC |
| Vanishing Point | 4,364 | Primary startup |

These checks do not exercise all browser paths, an empty expansion bay, a LAN adapter, a live dial or an online match. The older catalog, native broadband and SCIF variants have separate builds and are outside this test set.

## Hardware gate

Keep an untouched menu and spare VMU available. Verify normal boot first, then one developer bundle at a time. Use the exact source in the private manifest. Complete two game to browser to game cycles through the controller menus. Dial, exchange data, hang up and redial in each supported component. Check device detection with an empty slot, modem, BBA and LAN adapter in separate cold starts. Check controller response, VMU reads and saves on the spare, and normal boot with the package declined. A callback count proves only that the game's list builder ran. Real cache behavior, slot independence, VMU timing and network success require console testing.

## Modem driver requirements

The eight current US and JP networking bundles use 3,828 to 4,852 bytes of resident space. Every Katana modem module must validate the event handler through its slot 3 configuration fetch and identify exactly one supported physical modem data block. Plain, event and DreamKey profiles all watch event byte 3 mask 0x20. Ignore initial low, repeated low and RTS-only changes. Report a falling DTR edge once. Let outstanding Maple data drain, retry CLOSE with the same sequence and restart with a fresh session only after acknowledgment and DTR reassertion. Preserve the native callback contract. Only event profiles synthesize DCD. DreamKey also resets its native rings and preserves its parser hook.

The reload builder verifies a 2,176-byte common prefix of the replaced physical driver tables. The RX and TX staging queues occupy 512 bytes each starting at offsets 0x100 and 0x300 in that block. These tables are live for the original physical driver. Never use this layout alongside that driver. The active higher-level rings remain owned by the game. Use the final linked address even during GINSU staging. Rebind both pointers on every executable change, and clear them on launcher-only modules. Keep DMA and indices separate. Older in-place DCP drivers already link their state within the displaced modem slot.

Test with a stock GDI via M2W_TEST_GDI and tests/test_reload.py. Confirm disconnect and immediate redial independently in each browser and game. Check that the Pico reports MAPLE_CLOSE before the watchdog fires. A missing event still requires the firmware hangup fallbacks.

## ChuChu Rocket US gameplay hangup

Use the US V1.007 GDI with `--modem --events --dreamkey-return`. This is the original hardware-confirmed DTR case. The shared handler now applies to all verified Katana modem profiles. The gameplay driver stays open across calls. Its mdmAPI disconnect routine at `0x8c066334` selects command `0x81`, and the reuse path in `0x8c06634a` selects `0x82`. The stock getter at `0x8c072daa` exposes the line byte at `0x8c285508`. On event byte 3 mask `0x20`, only a falling edge of bit 0 requests a hangup. Opening starts at 3, disconnect ends at 0, and the next call restores 3. DreamKey retains its own handler.

The timer reports 0x30 to clear carrier. The Maple list builder drains pending transmissions and retries the same CLOSE until acknowledged. The next assertion starts a new session even when it arrived before the acknowledgment. The DTE registration and timer survive. Monitor line_events, line_bits, line_edges, closing, state, session and op in the private debugger. The Pico sees the normal MAPLE_CLOSE.

After installing a fresh Trial in disposable Flycast and reaching gameplay startup, run chuchu_trial.test_lines(trial, go, until). This uses the stock game open and disconnect functions, synthetic CONNECT and DMA replies, and a separate RTS-only test. Stop the process afterwards. It writes scratch memory and cannot resume normal play. On hardware, disconnect from network play, verify prompt PPP teardown, then reconnect twice without leaving gameplay. Compare with a browser round trip separately.
