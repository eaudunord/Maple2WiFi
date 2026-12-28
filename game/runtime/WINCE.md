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

This is a first hardware trial. The driver supports one pending read, write and event wait. Timeouts use an approximate 17 ms per submission. Some control operations are acknowledged without UART side effects. Full cancellation, immediate reopen under contention, device removal, mixed peripherals and long transfers still need hardware coverage. A missing adapter can leave OPEN retrying.
