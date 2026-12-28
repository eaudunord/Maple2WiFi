# WinCE modem trials

Experimental code and testing by ChatGPT 6.3 Astra. Keep the stock OS image. The loader applies four verified edits to RAM and leaves the disc untouched. Use the diagnostic CardManager with openMenu and Maple2WiFi enabled. Regenerate the menu once. The title must show **Packages 03 / WinCE**. Run the paired patch server, select the game through Maple2WiFi and choose **A Run trusted package** on the WinCE modem prompt. B starts the normal BIOS path. Use the modem option in the game.

| Game | Product | Package ID prefix |
|---|---|---|
| Sega Rally 2 JP | HDR0010 | 37446068 |
| 4x4 Evolution US | T41903N | BB9F7DBE |
| The Next Tetris US | T40214N | 7564F810 |
| StarLancer US | T40209N | 759AEE7C |
| Worms World Party US | T22904N | C8438A5C |
| Rune Jade JP | T14304M | 6DC47937 |
| Hundred Swords JP | HDR-0124 | AC2997A9 |

Identification covers all of IP.BIN plus 0WINCEOS.BIN. The local Rune Jade English and server variants and the Hundred Swords server variant share these hashes with their respective stock versions. Changes to other files are outside this identity. Keep any required server or translation edits. These packages include neither server edits nor an optional performance executable. Do not stack a SCIF OS replacement. Half-Life's custom CE distribution has its own transport selection and is outside these seven retail targets.

## Build

Use Python 3 and the DreamSDK sh-elf toolchain. Run from the repository root. Keep manifests and test captures private.

```
python game/runtime/wince.py stock.gdi trial.m2w --manifest trial.json
```

The builder validates the exact OS SHA-256 and product before reading the embedded XIP records. Rally also checks DWANGO, COREDLL and the game EXE. The manifest contains original bytes' hashes, file offsets, sizes, XIP addresses and symbols. The MWP1 reader checks the source and result hashes over the original file layout. The loader then removes the first 2048-byte CE record so the entry lands at 0x8c010000. MRL1 entry substitution and Katana fallback are disabled for this path.

## WinCE handoff

Packages 03 preserves the original 2048-byte load record at 0x8ce01000 after KOS exits. The six later bootstraps also compare the final record's destination plus length with SB_GDSTARD. The loader reads the final OS sector from the disc by DMA to its original destination, verifies the data and DMA end, then restores the borrowed staging bytes before package verification. Rally's earlier bootstrap skips this DMA step. Only the observed single-record layout is supported. IP.BIN stays intact.

For a Flycast regression, clear the 2048 bytes at 0x8ce01000 at loader main after the initial BIOS boot. A direct game boot can otherwise leave the right record and conceal the problem. Simulate the paired package and A button. Compare the full staged OS with the package result, then check an edited location again after the WinCE MMU starts. On StarLancer US, Packages 02 reloaded stock bytes at 0x8c0b1ca3. Packages 03 retained the patched byte there and the DMA end was 0x0c1ec800. This test covers startup only. On hardware, report any loader error verbatim and whether WinCE starts before testing dialing.

Sega Rally 2 JP reached the server on hardware with Packages 02. The adapter logged two raw connections and two closes. This leaves the full race and expansion hardware matrix open.

## Driver

Rally's SCIF conversion changed the compressed registry and the DWANGO device path. Other SCIF conversions selected serial through the CE image. This implementation keeps COM6, default.fdf and the game's own higher networking code. It redirects the embedded seg_rock DriverEntry literal to code in the displaced physical modem text. Driver state and two 512-byte queues occupy the displaced driver's writable section at +0x10000, cleared at registration. No persistent low RAM allocation is needed.

The CE WDM buffered interface uses the original IoCreateDevice and IoCompleteRequest imports and the observed CE dispatch layout. The first open wraps the Maple driver's register-write import. The wrapper checks the exact submission return address before using the caller's context in R8. Other calls forward unchanged. Rally, Rune Jade and the later builds have distinct locations. The two edits to the allocation and release sizes enlarge the existing 4 KiB DMA allocation to 8 KiB. The stock list remains first. A bounded request follows its last descriptor and replies start at +6144. There is no second DMA start or polling timer. Serial credit, sequence and retry handling come from the shared Maple encoder. DTR drop, cleanup and close initiate hangup.

This is a first hardware trial. The driver supports one pending read, write and event wait. Timeouts use an approximate 17 ms per submission. Some control operations are acknowledged without UART side effects. Full cancellation, immediate reopen under contention, device removal, mixed peripherals and long transfers still need hardware coverage. A missing adapter can leave OPEN retrying.

## Verification

All seven builds passed the host package replay including corrupted-input checks. Flycast booted private patched images offline and registered COM6 with the expected callback pointers and successful device creation. RAM matched all four edits. Worms opened, cleaned up and closed the driver during startup. An instrumented forced open in Rally and Rune Jade demonstrated their live Maple list paths. Rally also registered with BBA emulation on. A separate run with simulated package replies and button input verified the diagnostic loader's Rally handoff buffer. These checks did not reach live servers.

For the SH-4 fixture create a private ce_profile.h with the two lines below. Use an empty working directory with the repository path in SRC. These addresses are for the disposable preboot fixture only.

```c
#define WRITE_IAT 0x8c7ff000
#define LIST 35
```

```sh
sh-elf-gcc -ml -m4-single-only -Os -ffreestanding -nostdlib -I. -Wl,-T,"$SRC/tests/ce_trial.ld" "$SRC/tests/test_ce_wdm.c" -lc -lgcc -o ce.elf
sh-elf-objcopy -O binary ce.elf ce.bin
```

Run flycast_trials.rally_flow on a fresh isolated Rally boot. Expected result 0xce000000. The synthetic WDM requests and real Pico link state machine exercise a 2048-byte echo, stalled reader, lost reply, receive event, DTR drop, reopen and read cancellation.

## Hardware sequence

1. Start with Rally JP. Check package download, normal controls, dial, RAW_CONNECTED, lobby and a complete race. The stock number 0352002700 selects the direct TCP tunnel. PPP is not expected.
2. Disconnect, verify Maple CLOSE and dial again without resetting. Repeat with the BBA inserted and the expansion slot empty. Record any VMU or controller issues.
3. For the other six games verify modem responses, CONNECT, LCP, authentication, IPCP, login and gameplay separately. Try a rejected connection and two subsequent redials. Record the game, time, expansion hardware and last screen for log correlation.
