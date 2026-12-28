# Flycast port trials

> Historical development notes. Private test files and launch scripts mentioned here are outside the public release. See the [current checkpoint](../../CHECKPOINT.md) for setup, including the downloadable game packages.

Experimental work by ChatGPT 6.3 Astra. A private OpenMenu diagnostic build can embed the Unreal Tournament and Power Smash residents. Neither has a public catalog route. For the WinCE modem packages, including Sega Rally 2, see [WinCE](WINCE.md). None of these tests establish a working online session.

## Hardware diagnostic

Generate the residents in separate ut and ps subdirectories of a private directory. Add `-DM2W_DIAGNOSTIC_DIR=/absolute/path/to/that/directory` to the mounted catalog build with its usual pairing files. Use the resulting M2W.BIN in a private copy of Card Manager under tools/openMenu. Regenerate the card menu with Maple2WiFi enabled and keep the same Pico and server. Back up the original card and saves before testing.

After catalog lookup, an unmapped disc must match the IP CRC, executable length, CRC and startup literal. A tries the resident and B requests a normal boot. The handoff stages the code in the blank IP area and substitutes the startup literal. The resident restores it before checking the primary image. Green marks the gameplay Maple callback and cyan marks the browser callback. The border clears at callback 150. The diagnostic prompt and physical console handoff remain unverified.

## Unreal Tournament broadband trial

Build the optional ut_lan variant in its own sibling directory using the same US disc as ut. Reconfigure the menu after adding it. Build the paired Direct firmware with `-DM2W_BBA=ON -DM2W_TIMING=ON`. The public templates lack this experimental mode. A selects broadband, Y selects the modem resident, X applies only the RGB fix and B boots normally. Both UT residents include the RGB fix. X also works without a Pico and changes only the cable check at 1ST_READ.BIN offset 0xb8 (03 88 11 89 to 02 c8 11 8b). It installs no resident. The fix lasts for this boot only. Use the modem profile for the browser.

The broadband resident substitutes the adapter probe, open, close, transmit and receive-buffer callbacks in UTDC. The game keeps its Ethernet stack, DHCP client and socket code. The resident appends one transaction to the existing Maple list and invokes the stock driver completion routines. A local virtual Ethernet segment connects the game to the Pico. On split-address firmware, use automatic addressing or a free static LAN address in the game. See [BBA addressing](../../SD-CONFIG.md#virtual-broadband-adapter-addressing). LAN broadcasts stay on the virtual segment. The Pico routes supported IPv4 traffic through its Direct path.

The debugger test enters the stock LAN initialization and connection routines explicitly with Flycast BBA disabled. The host test in tests/test_bba.c accepts optional input and output paths to convert one raw Ethernet frame to a length-prefixed firmware reply for offline replay. This cannot validate physical DMA scheduling or game-server latency.

### UTDC Maple completion trial

For US T15125N v1.000, the game checks the Maple state, MDST bit zero and the bus lock in 0x8c01e8e6. Its success path processes the device responses and releases the lock at 0x8c01d474. At 0x8c01d478 the next call loads a literal at file offset 0xd500. Only the broadband resident redirects this literal from 0x8c01ec48. The original function still supplies the return value. The check in ports.py covers the stock hash, context, instructions and pointer. The existing finalizer at 0x8c01e6fc still builds the only network transaction. It also handles a reply if the completion path missed it.

The completion path checks DMA idle, session, sequence, opcode, byte count and response length. Claiming the response before the driver callbacks prevents duplicate delivery. Keep the DMA buffer on its own cache lines. The instrumented image including alignment and BSS ends at 0x8c00d7e0, 32 bytes below the exclusive 0x8c00d800 limit. Do not extend into the stack. The hook runs with interrupts masked, so monitor controller response, VMU operations, audio and frame pacing under sustained load. No additional Maple polls or firmware commands are involved.

Run `python3 tests/test_ut_dma.py` on a Linux host from the repository root. For a debugger replay on the verified game, stop at 0x8c01d478 with MDST clear and the virtual interface open. Supply a version 4 response in the resident's lan_dma buffer using the current session, sequence and opcode. Only DATA accepts payload. Stop at 0x8c01d47e and verify the returned r0 equals the word at Maple context + 0xfb0. Check report[11] for a complete frame and unchanged report[4]. At 0x8c01e82e ensure the following submission did not deliver the same reply again. Debugger injection does not reproduce electrical timing or the console cache.

The Pico's LOBBY_US next and total fields still end at the subsequent accepted request. They cannot measure when UT actually consumed the reply. Compare the displayed lobby ping over multiple refreshes. Other Katana games require confirmation of the entire callback path and timer scheduling before enabling this. The 12-byte call sequence alone has unrelated matches even within UTDC.

### UT transmit queue trial

The verified interface kick pointer at file offset 0x26dfe4 normally targets 0x8c1c66fc. The wrapper records the first pending frame behind an active send and calls the original routine. The enqueue path increments interface +68 and calls through +88. The queue head is at +60 and its frame length at +24. Only read these fields. The stock busy flag pins the TX data through driver completion. To keep both 512-byte directions and the existing resident limit, the driver reads the pinned buffer directly and snapshots it in the RX scratch area on close with interrupts masked. No new RX data is delivered after close. Test retries, close, reopen and controller activity under load.

The optional single file argument to the host test_bba executable replays concatenated instrumented DATA requests in wire byte order. It normalizes session and sequence for selected samples and outputs the firmware debug datagram. Debugger pauses and simulated ACKs make these durations unsuitable as performance measurements.

## Reproduce

Use a separate private working directory per game. Set SRC to the repository's game/runtime directory and GDI to the absolute stock descriptor. Use Python 3 and put sh-elf-gcc, sh-elf-nm and sh-elf-objcopy on PATH. Run the corresponding command.

```sh
python3 "$SRC/ports.py" ut "$GDI"
python3 "$SRC/ports.py" ut_lan "$GDI"
python3 "$SRC/ports.py" ps "$GDI"
python3 "$SRC/rally.py" "$GDI"
```

The two Katana targets share a build script. The script checks the IP area, exact executable hashes and library relationships. The generated port.json records SHA-256, original site bytes, file offsets, runtime addresses and symbols. Its profile fields in order are prefix CRC32, size, full CRC32, stack literal, DTE table, Maple finalizer function, timer literal, country literal, probe literal, transfer site and register selector. Actual EOL pointer offset is finalizer minus 5996. The SH-4 code uses CRC32 to guard known images in RAM. Only use trusted inputs.

The [trial helpers](flycast_trials.py) use the existing local Flycast debug harness with the interpreter, HLE BIOS and a fresh stopped emulator. They require a debug client with read, write, cmd and pc methods, a timed go(seconds) and until(address, seconds) breakpoint helper. No network service is needed for these tests. Timings depend on the host. Stop the emulator after each run. Do not attach to a session with unsaved work.

For Katana, start(g, go, until, directory) stops at the original startup routine after the IP bootstrap. It checks RAM, loads the resident and changes the simulated PC. The resident and zeroed BSS must fit 0x8c00c400 through 0x8c00d7ff. This is a temporary test arrangement. The game stack fill floor changes to 0x8c00d800. Stack high-water marks, instruction cache behavior, DMA and ownership across repeated transitions still need console verification. Do not assume the area survives every exit. The ROM on disc remains stock.

The report contains magic 0x4d325732, prefix and module CRCs, last bound profile number, number of Maple list callbacks, DTE opens, total successful bindings, transfer address or loader CRC, GINSU source address and sector count. A failed match leaves the previous binding counters in place. Check both CRCs and the live table with check(g, manifest, module).

## Unreal Tournament US T15125N v1.000

Use the stock US image. Each verified bootstrap binding applies the SCIF release's RGB fix in RAM at 1ST_READ.BIN offset 0xb8 (0x8c0100b8). The four bytes change from 03 88 11 89 to 02 c8 11 8b. The build checks the RGB-only result against the SHA-256 of the decoded SCIF bootstrap. UTDC keeps the Maple transport. Boot normally skips the resident and RGB fix.

Flycast automatically substitutes cable type 3 for this title. In the debugger, forcing the cable probe result to 2 after binding took the branch to 0x8c0100e0 and reached UTDC with both hooks and 663 Maple callbacks. Physical RGB output still needs testing.

The exact 244-byte GINXFER code at offset 0x2000 and the header's staged source and sector count gate binding. The launchers compute the transfer address in R9 or R8. The test replaces the MOV before JSR, keeps the original stack store in the delay slot and places a pointer in alignment words after the return. It patches the staged image before GINSU copies it. GINSU retains its own register setup and RTE. No changes to global BIOS vectors.

| Profile | Module | CRC32 | Flycast observation |
|---|---|---|---|
| 1 | 1ST_READ.BIN | 14f8aa93 | Stock GINSU boot selected UTDC |
| 2 | UTDC.BIN | 46509b88 | DTE and EOL pointers read back, Maple callbacks advanced |
| 3 | 2_DP.BIN | 4ed6f8aa | PlanetWeb reached 358 callbacks and one DTE open |
| 4 | 2_ACC.BIN | 6f74e9e7 | DreamKey reached 265 callbacks |

UTDC chooses a browser using the flag at 0x8c218a90. Separate runs used the debugger to set that flag and enter the stock selector at 0x8c05b290. Both loaded from disc. The account profile uses the DreamKey ring and CONNECT epilogue logic from the Daytona trial. PlanetWeb issued OPEN and advanced to polling on simulated adapter acknowledgements. No dial or PPP exchange was verified.

PlanetWeb copies MAIGO to low RAM independently of GINSU. Only the jump literal at file offset 0x4dbc is redirected. The copy destination stays intact. In the final bootstrap trial PlanetWeb reached 354 callbacks. The ut_return helper sets the simulated status register and forces the stock load and exit routines, bypassing UI and prior setup. The 14,856-byte MAIGO image matched a known CRC. The bootstrap and UTDC bound again, bringing total bindings to five. The returned game reached 434 callbacks with both hooks verified. Normal menu exit and DreamKey return remain unverified.

For a repeat, call go(16) after start, then check UTDC.BIN. The test helper ut_browser(g, go, manifest, account) requires an interruptible game thread. A breakpoint at 0x8c1e35a8 helped sample one. Use a fresh run for each choice. This is a forced transition.

## Power Smash JP HDR-0113 v1.002

The published SCIF delta's decoded SHA-256 matches RTS_FLOW_TEST and DTE_ORIGINAL_STORAGE_HWFLOW_TEST1 locally. It changes the DTE table, a physical transport body and the LCP rejection handler. The gameplay trial uses the shared Maple transport with SCIF-compatible event and status initialization, then the once-per-open 0xb0 carrier notification after CONNECT. The SCIF LCP echo replacement is absent. Check echo handling and Iwango handoff before claiming equivalence.

Gameplay CRC 6611c196 reached 375 Maple callbacks. The browser path reads SG_DPLDR.BIN into 0x8c008300 and jumps through a saved argument. The earlier common jump pattern alone misses this path. The private reader literal at file offset 0x225828 now wraps the original 0x8c23a2be read and checks the loader CRC before arming its final jump. Browser CRC df287c26 reached 112 callbacks with the EOL pointer verified.

The browser can also read MAIGO directly and call its destination through R11. The wrapper at file offset 0x57a38 preserves the destination and arms the CRC-checked loader after the read. With the startup literal substituted during bootstrap, the gameplay, browser and returned gameplay profiles reached 280, 273 and 310 callbacks respectively. Both table entries were checked after return. These were debugger-assisted calls to 0x8c235810 and 0x8c067968 on interruptible threads. Earlier forced transitions during rendering stalled. Reproduce with start(..., bootstrap=True), go(18), then ps_switch(g, go, until, manifest, True) and again with False. Normal controller selection, browsing, peer play and redial remain open.

## Sega Rally 2 JP HDR0010 v1.04, earlier SCIF and emulator investigation

The WinCE image includes sh4ser.dll, wdmlib.dll and maple.dll. Their ROM addresses and section hashes come from the ROM header and object records in rally.json. Flycast readback matched SH4SER startup at 0x8c0fe070 and the Maple section at 0x8c145000. These are initial RAM aliases, not proven running virtual addresses. The known serial OS changes lie in compressed default.fdf and its size field. DWANGO's device path changes from COM6 to COM1 at file offset 0xe5e6. The optional performance executable is separate.

[rally.py](rally.py) resolves the game's own COREDLL ordinal exports, finds 14 DWANGO import thunks and cross-checks the CreateFileW call. The SH-4 fixture uses stand-in targets and isolated counters. The pre-boot rally_relays test verifies register arguments, PR, stack, status and one increment per call. It does not install code into a loaded DLL. Early debugger attachment also encountered a WinCE exception stop. Late attachment checked RAM only.

Run `python3 "$SRC/rally.py" "$GDI" ram.bin` on a private 16 MiB main RAM capture in physical order. Two separate stock boots at 20 and 65 seconds matched both ROM code hashes and nine driver callbacks each at object aliases 0x8ceacb4c (SH4SER) and 0x8ceac87c (Maple). These are observations only. Scan each time. The title screen capture contained the DWANGO name but no complete matching thunk or resolved import page. The scanner checks relocated literals and export targets independently across all 14 calls. A missing match does not prove a DLL is absent.

The stock executable contains the UTF-16 dial number 0352002700 at file offset 0xa6a98. Direct firmware routes that dial to shumania.ddns.net port 21330 using transparent TCP with Nagle disabled. The loopback test supplies the DNS result and exercises a binary tail arriving with the dial command. Only Maple CLOSE, disconnect or EOF terminates the binary stream. The eventual WinCE shim must propagate line hangup explicitly. No server calls were made.

The [serial endpoint](ce_serial.h) shares the existing Maple encoder, credit checks and retry state. It supports one pending operation per direction on a serialized worker. The WinCE shim must supply at least 1,024 bytes of exclusive modem storage through ce_open and retain it through the final close acknowledgment. Forward DTR changes through ce_dtr. This remains a fixture until wired into a game driver. The [fixture](../../tests/test_ce.c) runs the Pico protocol and endpoint together, pauses RX, fills both queues, retries lost replies and verifies 2048 bytes and cancellation. The SH-4 build disables locks for the single-threaded fixture. It has no access to real peripherals.

Build in a private scratch directory with SRC set to the repository root. Call rally_flow(g, go, directory) with a fresh stopped emulator and the stock Sega Rally 2 GDI. Success returns 0xce000000.

```sh
sh-elf-gcc -ml -m4-single-only -DSH4_TRIAL -Os -ffreestanding -nostdlib -Wl,-T,"$SRC/tests/ce_trial.ld" "$SRC/tests/test_ce.c" -lc -lgcc -o ce.elf
sh-elf-objcopy -O binary ce.elf ce.bin
```

The later WinCE build replaces the WDM driver and retains the stock DWANGO handle path. See WINCE.md for limitations. The pre-boot fixture addresses are unsafe in running WinCE.

### Power Smash startup trace

PS_TRACE is confined to the Power Smash profiles. A PS01 snapshot uses one existing list slot every 64 callbacks before CONNECT and a separate reply area at dma + 256. It can defer an active pre-connect transfer by one poll. Normal stream sequence and ACK state stay intact. The patched Open and timer functions do not send any new game callbacks.

PS_DTE module 1 is gameplay and 2 is the browser. polls counts finalizer calls. opens counts entry to the wrapper. api indicates a valid callback table. get, put, status and event indicate non-null entries 0, 1, 2 and 4. timer_return means the registration call returned and ticks counts pump entries including a final close drain. submit counts prepared stream requests including retries. seq advances on acknowledged transactions. tx and rx are the low bytes of producer counters. closes records shutdown attempts. state 0 is inactive, 1 is opening and 2 is active. op is the pending stream opcode. The first three 16-bit counters and sequence wrap. If there is no PS_DTE at all, inspect the installed menu, border, active module and DMA list capacity before inferring that a modem call failed.

Flycast verified the gameplay table and first pre-open snapshot. A debugger fixture supplied an inert callback table and timer, invoked Open and the pump, and checked the next snapshot and subsequent normal submission. The firmware host test decodes the same snapshot into a debug datagram. Natural dialing, console DMA and timer scheduling remain unverified.

### Power Smash gameplay Open regression

Trace the stock JP v1.002 menu through Network, the first submenu choice, terms acceptance and line 1 confirmation. The driver factory at 0x8c25c474 copies three function pointers from 0x8c25c578 into 0x8c563e78 on each dispatch. The call at 0x8c155ca2 uses the first entry. Stock reached 0x8c25c506 and returned 0. The network selection reached Open without hitting the watched ID loads during that interval. Earlier boot probes are a separate question.

The old Maple Open returned 0 but left the supported event mask at 0x8c547818 zero. At 0x8c155f7c the game tests bit 0x20 of the byte at 0x8c54781b. Failure branches to a permanent loop at 0x8c155fb8 under interrupt mask 15. The game stopped submitting lists before the next trace packet could show Open. The working SCIF entry at 0x8c282f18 calls API slot 4 with 0xffffffff followed by slot 2 with 0x30. Their handlers at 0x8c15763c and 0x8c157624 populate the event mask and initial status. The resident uses the supplied callbacks on every gameplay Open. The browser originally skipped these callbacks. See the separate browser trace below.

Stop before the JSR and remove its breakpoint. Use ps_open_check in flycast_trials.py with the SCIF entry or the resident _opened address. Both reached 0x8c155cd6 with the expected state. With debugger-simulated Maple acknowledgements, OK and CONNECT 115200, the revised game sent ATE0%C0\N0M0, a tone dial and a valid 45-byte escaped LCP Configure-Request (MRU 512, PFC, ACFC, ACCM 0, FCS residue 0xf0b8). Test physical PPP, IPCP, lobby, a peer match and redial separately.


### Power Smash Dream Passport Open trace

In JP v1.002, use ps_switch to load 2_DP.BIN, select the Power Smash link and confirm the connection. The original browser loader and Maple callback ran. With revision 8, the browser dispatched through 0x8c114a36 into the resident Open. The watched extra hardware probes did not trigger between link selection and Open. The callback table at 0x8c180758 contains status and event handlers at 0x8c1470e0 and 0x8c1470f8. Open returned zero but the event mask at 0x8c45e3c0 stayed zero. The bit 0x20 test at 0x8c114d10 led to a self-branch at 0x8c114d4c with interrupts masked. This prevents a later Maple snapshot from reporting that call. The hardware log also shows polling resumed after a gap with opens still zero, so the observed emulator stall may not fully explain that hardware attempt.

The candidate enables the same Open and carrier callbacks as gameplay. Stop at 0x8c114a36, clear the breakpoint and call ps_browser_open_check(g, until, m["symbols"]["_opened"]). After a fresh Flycast boot the check observed status 0x30, mask 0xffffffff and a return to 0x8c114a6a. Simulated Maple acknowledgements, OK replies and CONNECT 115200 yielded AT, AT&F, AT&C1&D2, a tone dial and a 45-byte escaped LCP Configure-Request with MRU 1500 and FCS residue 0xf0b8. Carrier status reached 0xb0. Browser PPP completion and page access still require a hardware test.

### Power Smash browser trace, revision 10

The resident checks four browser literals at build time and redirects them only after matching the browser CRC. It records the initial line test at 0x8c0eeede, the actual line request at 0x8c0cd668, the alternate probe at 0x8c15a64a and the driver factory at 0x8c114a2a. The wrappers pass through the original argument and result. They issue no additional hardware reads. The observations persist across pauses in polling until the browser reloads. Each result is the low byte of the latest return value, printed as a signed byte. A flag records whether the call was seen at least once. Repeated attempts in one browser session can retain earlier results.

Every other existing pre-connect PS01 slot in module 2 now carries a PS_BROWSER sample. No firmware change or additional Maple transfer is needed. Detected and selected are snapshots of the low bytes at 0x8c28f384 and 0x8c28e4c4. Dial_arg is the actual driver argument. Factory indicates entry, factory_hook indicates that the factory returned the resident Open pointer at least once, table_hook checks the current literal and copy_hook checks the current dispatch copy. The opens count still measures actual calls. A zero copy_hook before the first factory call is normal.

The unmodified Pico serializes these records as PS_DTE state=3 with ticks high byte 0xd9. The updated debug server translates them into PS_BROWSER lines. For an older running server, call debug_server.browser_trace on the PS_DTE portion of a recorded line. Ordinary PS_DTE samples are unchanged.

In the BBA-enabled Flycast run, select the Power Smash link and confirm. The captured PS01 payload after dispatch was 0081d90100cc0101080201030001000c. Expected detected=1 selected=1 dial_arg=1 dial_rc=1 factory=1 factory_hook=1 table_hook=1 copy_hook=1 opens=1. The optional detection calls were unseen. Simulated OK and CONNECT responses led to LCP. This test does not establish physical browser connectivity.

### Expansion slot review and Power Smash revision 11

Follow the [expansion slot requirement](../../PROTOCOL.md#required-expansion-slot-independence) for every network profile. The ports.py manifest lists direct PC-relative loads of common slot addresses per executable in slot_review. A redirected field refers to the literal itself. A stock literal may be protected by a replaced caller or a virtual condition. Trace indirect calls, derived addresses and actual control flow separately. UT's bootstrap has its own hardware query at file offsets 0x18134 and 0x1813c. Reachability and impact on the selected profile require verification.

Power Smash redirects the fallback adapter check to the virtual country byte 2. Its nonzero value branches to the stock absent-alternate-device result before the 0x55/0xaa write test. The other probe returns the same 0xffff0001 result as the stock query for a nonzero country. The trace records its low byte 1 if called. The model read at 0x8c343c42 sees 0x10. Dedicated reset pointers in both modules now point to a private RAM latch in report[11], initialized on each bind. General G2 access stays unchanged.

Run ps_slot_check(g,m,module) after the primary callback starts, after ps_switch to 2_DP.BIN, and again after returning to 1ST_READ.BIN. Check browser dispatch separately with ps_browser_open_check. The resident uses SH linker relaxation and puts the full 96-word aligned DMA buffer first in BSS. The linker still enforces the 5120-byte limit.

## Phantasy Star Online Ver. 2

The [stock PAL hardware trial](pso/README.md) uses MRL1 for temporary staging. It requires no debugger to install the driver on a console.

### Earlier US experiments

The US offline BBA test passed with Flycast EmulateBBA both off and on, with NetworkOutput disabled. A debugger staged 1,608 bytes in the loaded gameplay image. PSO's selector then installed the virtual driver. The code, 3,076 bytes of state and 1,024-byte DMA window fit inside replaced BBA routines. Both trials preserved the map patch and cleared low-memory area.

A full-sized echo survived retransmission and the second session exchanged DHCP traffic with the host build of the firmware. PSO's receive ring held both 342-byte replies with the expected address, subnet mask, gateway and DNS. The fixture generated the client requests and invoked the provider. The normal menu, live Pico and login remain untested. No catalog entry is available.
