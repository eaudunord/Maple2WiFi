# Windows CE game patches

The loader applies a verified patch to the operating system in memory. Use the modem option in the game. See the [game list](../../patches/packages/README.md) for downloads.

| Game | Product | Package ID prefix |
|---|---|---|
| Sega Rally 2 JP | HDR0010 | 37446068 |
| 4x4 Evolution US | T41903N | BB9F7DBE |
| The Next Tetris US | T40214N | 7564F810 |
| StarLancer US | T40209N | 759AEE7C |
| Worms World Party US | T22904N | C8438A5C |
| Rune Jade JP | T14304M | 6DC47937 |
| Hundred Swords JP | HDR-0124 | AC2997A9 |

**Rune Jade** builds labeled **modem 03 + server** target the original Japanese v1.027 GDI. The CD driver updates the server address in RUNE.EXE and the lobby routine in IWLOBBYENGINE.DLL when WinCE reads them. The Japanese text stays intact. A translated or rebuilt image can share the same boot files while storing the game at different disc locations. Use the original layout for this trial.

**Hundred Swords** builds labeled **modem 03 + server** and **modem 04 + server** target the original Japanese v1.005 GDI. Revision 04 adds the updated Maple acknowledgement handling and keeps the 192-byte receive limit. Use a server-patched disc only with modem-only builds. The first combined build (02 + server) black-screened before startup on hardware. Both versions of the disc have the same package ID, AC2997A9.

The initial sector check runs in the CD driver’s own mapped code, in space reclaimed from a mount debug message. Only reads overlapping the networking DLL sector range call the patch routine in the modem DLL. The original buffer release loop stays intact.

On this title the WinCE CD driver checks completed reads of GAMESETTING.DLL and IWLOBBYENGINE.DLL. It applies the server address and lobby change to the read buffers before WinCE releases them. The two edits repeat on reload and skip data that already differs from the stock bytes. The builder verifies both complete input and output DLL hashes. The running driver checks the original sector positions and 24 bytes at each site. Repacked discs with relocated files may match the OS identity but miss the edits.

Identification covers all of IP.BIN plus 0WINCEOS.BIN. Changes to other files are outside this identity. Use the original OS image when building a networking patch.

## Build

Use Python 3 and the DreamSDK sh-elf toolchain. Run from the repository root. Keep manifests and test captures private.

```
python game/runtime/wince.py stock.gdi trial.m2w --manifest trial.json
```

The builder validates the exact OS SHA-256 and product before reading the embedded XIP records. Rally also checks DWANGO, COREDLL and the game EXE. The manifest contains original bytes' hashes, file offsets, sizes, XIP addresses and symbols. The MWP1 reader checks the source and result hashes over the original file layout. The loader then removes the first 2048-byte CE record so the entry lands at 0x8c010000. MRL1 entry substitution and Katana fallback are disabled for this path.

## WinCE handoff

Packages 03 preserves the original 2048-byte load record at 0x8ce01000 after KOS exits. The six later bootstraps also compare the final record's destination plus length with SB_GDSTARD. The loader reads the final OS sector from the disc by DMA to its original destination, verifies the data and DMA end, then restores the borrowed staging bytes before package verification. Rally's earlier bootstrap skips this DMA step. Only the observed single-record layout is supported. IP.BIN stays intact.

## Driver

Rally's SCIF conversion changed the compressed registry and the DWANGO device path. Other SCIF conversions selected serial through the CE image. This implementation keeps COM6, default.fdf and the game's own higher networking code. It redirects the embedded seg_rock DriverEntry literal to code in the displaced physical modem text. Driver state and two 512-byte queues occupy the displaced driver's writable section at +0x10000, cleared at registration. No persistent low RAM allocation is needed.

The CE WDM buffered interface uses the original IoCreateDevice and IoCompleteRequest imports and the observed CE dispatch layout. The first open wraps the Maple driver's register-write import. The wrapper checks the exact submission return address before using the caller's context in R8. Other calls forward unchanged. Rally, Rune Jade and the later builds have distinct locations. The two edits to the allocation and release sizes enlarge the existing 4 KiB DMA allocation to 8 KiB. The stock list remains first. A bounded request follows its last descriptor and replies start at +6144. There is no second DMA start or polling timer. Serial credit, sequence and retry handling come from the shared Maple encoder. DTR drop, cleanup and close initiate hangup.

## Reply timing

### 4x4 Evolution comparison

Build the default package for 192-byte replies. For an experimental comparison use `python game/runtime/wince.py disc.gdi 4x4Evolution.m2w --wide-rx` with the US disc. This produces the RX224 label. Only one package per disc identity can be served at a time. Check `rx_limit` in the debug log to verify which size was negotiated. Older firmware falls back to 192 after three unanswered OPEN requests. Uploads remain capped at 192.

In an isolated Flycast serial test, the worker delivered 56 and 192 bytes in one exchange with either limit. A 193-byte read took two exchanges at 192 and one at 224. Queued bursts of 814 and 857 bytes took five exchanges at 192 and four at 224. A lost reply added one exchange. A wider reply takes more bus time when the extra bytes are used. Compare VMU saves, controller response, lobby times and gameplay on hardware. These tests do not measure Internet ping.

### Standard driver

The driver now processes incoming bytes before checking pending reads and calculating the next receive credit. On 4x4 Evolution and the other five later builds, the Maple worker also checks for a reply after it processes the controller results and acknowledges a successful transfer. The driver checks the exact call site and success flag. A lost response or a busy driver leaves the normal submission path available. Sega Rally 2 uses the older submission path. Neither path adds polls or increases the 192-byte serial limit.

The [serial tests](../../tests/modem_trials.py) measure additional Maple submissions between a completed 56-byte reply and delivery to a pending read or receive event. They exclude the network, time waiting for the initial Maple transfer, and the game's own processing. At 60 Hz each additional submission costs about 16.7 ms.

| Path | Pending read | Receive event |
|---|---:|---:|
| Original driver | 2 | 1 |
| Updated submission path | 1 | 1 |
| Successful completion path | 0 | 0 |

These are emulator results. A game's server list may include network round trip, server processing and its own refresh interval. Compare multiple refreshes of the same server with the same connection settings.

## Limitations

This is a hardware trial. The driver supports one pending read, write and event wait. Timeouts use an approximate 17 ms per submission. Some control operations are acknowledged without UART side effects. Full cancellation, immediate reopen under contention, device removal, mixed peripherals and long transfers still need hardware coverage. A missing adapter can leave OPEN retrying.
