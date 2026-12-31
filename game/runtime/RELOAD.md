# Reapplying edits when a game loads another executable

A patch can work in the lobby and disappear when you start a match. Check which programs the game loads on the way in and on the way back. If it reloads code you've changed, arrange for the patch to run again at that point.

## Choosing a network path

Try broadband first when the game supports it. Check the game and each browser separately. The scanner can find a modem library in a game that also supports broadband. You'll need a matching game profile to build the broadband patch.

If you choose modem emulation, write down why. For example, a private server may need a VPN route available only over the modem's PPP connection.

PSO Ver. 2 requires separate review. Its bootstrap and gameplay use low RAM, so the usual 16 KiB resident is unsafe. Preserve any regional Ultimate map payload at IP offsets 0x150 through 0x1B9 inclusive and the corresponding gameplay tables. A US DreamKey match describes the browser only. The [PAL package](pso/README.md) uses a temporary handoff and installs the driver into the gameplay image.

## Expansion slot requirement

Every Maple2WiFi networking patch must work after a cold start with a modem, broadband adapter, LAN adapter or empty expansion bay. This includes boot and intro programs, gameplay, browsers, connection utilities, disc loaders and returns to earlier executables. Native hardware must never be needed to pass a menu check or perform a reset. Verify that each connection actually reaches the Pico. A successful connection through an installed BBA could mask a missing hook.

The modem builder inventories PC-relative P1/P2 references to the modem aperture in recognized Katana modules. It handles the two-call ID helper independently of DTE detection. It also redirects the known model and reset pair in embedded and external low-memory launchers. The external loader must match its whole-image CRC before these pointers are changed. The DreamKey return check validates the substituted pointers and the original bytes on either side. Raw file edits without networking leave modem detection alone.

An unknown referenced modem literal in a recognized launcher blocks export. A static pass cannot establish whether code uses computed addresses, P0 addresses, another bus interface, an unrecognized executable or a different path through the original driver. Keep emulator smoke checks separate from hardware results. The same hardware requirement applies to the legacy catalog and broadband routes even though their builders differ.

## What can you reuse from another game?

The builder on your PC looks for library code and the places that call it. It creates a small program that stays in memory during play. This program, called the resident, recognizes files by their contents and keeps a list of changes for each one. It doesn't need to know the game's product number.

Give the builder your own GDI and a folder of edited files. Keep the original paths and file sizes. The builder works out the addresses. Each time the game loads an original file in a way the resident recognizes, the resident applies your changes again.

Check three things before relying on this.

1. Can the loader enter the first executable safely? The experiment requires a particular Katana startup sequence with the entry pointer at byte 44. P1 and a narrower standalone P0 modem layout are recognized.
2. Can the current program hand the next file to the resident? GINSU, the Sega low-memory launcher and the DreamKey return path are separate mechanisms. A recognized browser file alone cannot establish how a game launches it.
3. Does a modem module use a known interface? DTE Open, Close, event handler, timer, Maple list finalizer, identity routines and reset accesses are checked separately. Matching DTE code alone is insufficient. Select the event convention after reviewing the caller.

## Build a network trial

Include the [Maple timing audit](../../tools/maple_audit/README.md) for every new game or revision. The trial builder saves a report beside the patch. Run the same test twice in Flycast, once with delayed replies. Review the buffers the game uses for controller transfers and repeat the test on a console. Record coverage separately for startup, network gameplay and browser transitions.

For the [reviewed disc profiles](build_trial.py), use Python 3 and DreamSDK with the SH-4 compiler and binutils on PATH. From the repository root, run the following command with your original GDI and an output folder.

```text
python game/runtime/build_trial.py "game.gdi" trials
```

The builder identifies the disc, checks the required modules and produces a `.m2w` package and a local `.dma.json` timing report. Copy just the package into the patch server’s packages folder. Replace any older package for the same disc. Choose the developer package in openMenu. A successful build verifies the input and patch layout. Test the connection and a second connection after hanging up.

| Game | Connection to select |
|---|---|
| Bomberman Online, Culdcept II, Outtrigger, PSO Ver. 2, Quake III Arena, Unreal Tournament | Broadband for gameplay. Culdcept II uses modem emulation for its browser. |
| Jet Grind Radio, Sega Marine Fishing, Star Wars Racer | Browser only, using modem emulation |
| Other trial profiles | Modem |

The profiles target stock discs. They do not import translations, performance tweaks, account changes or PSO map data. Unreal Tournament includes RGB support. See [Windows CE](WINCE.md) for Rune Jade’s server changes. The experimental builder covers a subset of the project. The [published packages](../../patches/packages/README.md) have their own release schedule.

### How the trials load

- NBA 2K2 and NFL 2K2 load MAIN.BIN after their shared launcher. Their exact transfer sizes are checked separately. The larger secondary files do not increase the boot file limit. Both games and Ooga Booga use the original 4 KiB transmit and receive buffers, with one byte reserved to distinguish a full queue from an empty one. Hangup requests close the Maple session.
- Pro Yakyuu checks each completed load into its network overlay area. It only installs the callbacks when the complete NET_DLL.BIN matches.
- F355 Challenge uses a gap in the main executable for gameplay. The final browser jump moves the browser hook into low RAM. A matching return reinstalls the game driver. These stages are specific to this release.
- Culdcept II and Outtrigger use the native Ethernet provider with a four-frame transmit queue. Quake III and Bomberman Online use the same Ethernet interface family as Unreal Tournament. No driver starts a second Maple poll.
- Bomberman Online US keeps the original subnet checks for static addresses. For DHCP, it also checks whether the primary DNS address is empty. If so, the game collects DNS from the lease even when the saved manual DNS flag is set. This changes only the temporary flags used to build the DHCP option list. It leaves the console's saved settings alone.

### Bomberman broadband regression checks

Test automatic DNS, an empty manual DNS field, and a valid manual DNS address. Confirm the game sends its first lookup after the DHCP acknowledgement. The ADNS ticket error can occur before any lookup when the primary resolver is zero. Check both the error dismissal and normal lobby exit, then reconnect. A Maple close message confirms the adapter saw a close request. It cannot confirm that the game returned safely to its menu.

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

Normal game hooks leave the video border alone. Define `M2W_VISUAL_DIAGNOSTICS` when compiling a driver to enable its temporary color indicators for local testing. The reporting counters and Maple telemetry work in either build.

The Sega Tetris JP trial enables `--dreamkey-return` for one verified Dream Passport 3 executable. The L-menu confirmation reaches a command 3 call through a private BIOS pointer at file offset `0x57a4c`. The builder checks the entire browser digest, the pointer and its sole caller. The runtime checks the armed launcher again before returning to the game. No other Dream Passport version inherits this match.

Jet Grind Radio US uses the ordinary launcher hooks. For a controller test, load a save with Garage access and select Internet. Verify the browser while it owns the executable area. After Exit to Game, wait for the next successful binding before checking the main executable. The disc loader overwrites browser memory during this transition.

Hardware test (2026-12-29, US browser build `8c27bfb3566f`): The tester confirmed repeated browser connections and successful returns to gameplay. The adapter log independently shows two separate PPP connections and disconnects with this build.

The package binds the 32 KiB IP region and stock primary to a SHA-256 digest. It carries a separate SHA-256 of the payload. The loader stages the package in the existing 16 KiB window from `0x8c004000` up to `0x8c008000` exclusive. The first entry restores the original startup literal before calculating the stock checksum. The stock stack floor stays unchanged. The linker checks the entire footprint including queues, DMA storage, tables and sparse edits. There is no extra resident copy of a complete executable. Sparse replacement bytes still occupy RAM for the life of the resident. A larger SD card does not increase this budget.

GINSU runs the check on the staged image before the stock transfer. The loader program, its computed address, source extent and rounded sector count are checked. A different path hooks an identified disc reader or the final jump into a 14,856-byte low-memory launcher. A read destination must remain the original address. When a validated launcher has loaded a module, the final jump passes through the resident. This path uses the largest profiled size as its read bound because the entry lacks an independent byte count.

Some programs load one launcher from disc and execute a second copy embedded inside the current program. The builder checks the SHA-256 of the entire 14,856-byte embedded copy and requires one recognized reference before installing its final jump. An unknown copy is skipped. Other launch paths can still work. Daytona USA uses the embedded path to enter DAYNET.

The US Daytona DreamKey browser uses a shared literal at offset `0x51e10` for both the MAIGO read destination and the later call. The reload builder leaves that literal intact. It checks the root MAIGO image, exit code, reference distances and original reader signature before redirecting the private reader at `0x51e14` through `after_read`. A successful read still needs a matching launcher CRC before the resident arms its final jump. The normal build uses `--modem --events`. This path does not require ChuChu's `--dreamkey-return` option.

For an offline US v1.004 regression, boot the matching resident and check the four bindings in order. Invoke the browser launcher at 0x8c01c688, browser exit at 0x8c061d6e and network launcher at 0x8c0482c4 from a running game thread, waiting for each module to initialize. Expect 1ST_READ, 2_DP, 1ST_READ and DAYNET. Check the browser entry launcher CRC 0x0c2470a3 and return launcher CRC 0x0ced9986, zero binding misses and advancing Maple callbacks in DAYNET. These debugger entry points are specific to the verified image.

At each recognized handoff the resident filters on the first 256 bytes, then checks the full candidate CRC32 and the complete write range list before committing. A miss or ambiguity leaves the target unchanged. CRC32 guards against accidental mismatch on trusted media. It provides no authentication. An unrecognized loader or module can end the chain, including all subsequent edits. These are whole-program transitions. Arbitrary GD reads, textures, archives, movies, shared data files, partial overlays, WinCE and BIOS restarts remain outside the reload design. [WinCE OS packages](WINCE.md) use a separate path. DCLOAD, multi-disc state and other users of the low window can conflict.

## Reproducing the checks

Run `python tests/test_reload.py`. Set `M2W_TEST_GDI` to a local candidate for additional signature and mutation checks. The optional compiler test uses synthetic data. In an isolated interpreter session, pass the existing Flycast Debug object to `reload_trial.Trial(g, package, manifest)`. Install at IP bootstrap with `install(go)` or `install(go, bios=True)` for a full BIOS. A missed bootstrap aborts the trial. Resume into each executable and call `verify(name, bindings)` after initialization. The helper checks the selected profile, actual RAM writes, code integrity, an unused-memory guard and Maple callbacks for modem modules. The GINSU rejection test uses `reject_staged(until, module, offset)` in a fresh trial. Stop the emulator after that test. It deliberately changes simulated RAM.

The 16 report words record magic, attempts, active module index, path, source, bound, prefix CRC, full CRC, misses, successful bindings, transfer code, launcher CRC, launcher arms, Maple callbacks, Open calls and modem kind. Paths 1, 2 and 3 mean initial entry, GINSU and low launcher. Counts for callbacks and opens restart for each bound module.

## Modem driver requirements

The eight current US and JP networking bundles use 3,828 to 4,852 bytes of resident space. Every Katana modem module must validate the event handler through its slot 3 configuration fetch and identify exactly one supported physical modem data block. Plain, event and DreamKey profiles all watch event byte 3 mask 0x20. Ignore initial low, repeated low and RTS-only changes. Report a falling DTR edge once. Let outstanding Maple data drain, retry CLOSE with the same sequence and restart with a fresh session only after acknowledgment and DTR reassertion. Preserve the native callback contract. Only event profiles synthesize DCD. DreamKey also resets its native rings and preserves its parser hook.

The reload builder verifies a 2,176-byte common prefix of the replaced physical driver tables. The RX and TX staging queues occupy 512 bytes each starting at offsets 0x100 and 0x300 in that block. These tables are live for the original physical driver. Never use this layout alongside that driver. The active higher-level rings remain owned by the game. Use the final linked address even during GINSU staging. Rebind both pointers on every executable change, and clear them on launcher-only modules. Keep DMA and indices separate.

Test with a stock GDI via M2W_TEST_GDI and tests/test_reload.py. Confirm disconnect and immediate redial independently in each browser and game. Check that the Pico reports MAPLE_CLOSE before the watchdog fires. A missing event still requires the firmware hangup fallbacks.
