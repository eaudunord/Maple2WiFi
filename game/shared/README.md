# Katana shared hook 01

Experimental work by ChatGPT 6.3 Astra. The earlier AFO-only RAM loader reached an online match on a Dreamcast. The shared build needs hardware testing. The two builds use the same Maple protocol. No firmware change is required.

For the paired whitelist, patch server and fallback menu, see [Catalog 01](CATALOG.md).

For the separate ChuChu Rocket! game and browser test, see [Cycle 01](CYCLE.md). It requires matching Pico firmware.

## Scope

One SH-4 driver and one installation algorithm serve all three entries. The release table contains disc identity, file length and CRC32 only. There are no per-title offsets, patch streams or driver choices. Loader checks are for accidental revision mismatches. Use trusted stock discs.

| Test release | Product | Version | Disc |
|---|---|---|---|
| Alien Front Online US | MK-51171 | V1.000 | 1/1 |
| Gundam Federation vs Zeon JP | T13306M | V1.000 | 1/2 |
| Gundam Federation vs Zeon DX JP | T13306M | V1.000 | 2/2 |

The openMenu product filter is a convenience. The loader independently checks IP.BIN and the entire stock executable. Unknown releases, changed binaries, mismatched identities and missing or ambiguous required patterns stop before installation. The loader never writes to a game disc. Reset clears the hook.

## How the interception works

The boot handoff gives the loader access to the executable before startup. The loader finds a particular Katana library by its original function fingerprints and relationships between SH-4 instructions, literal pools and tables. The fixed distances in install.h describe that library revision. A new layout needs review even if its disc identity is added.

1. The G2 probe uses two calls to a shared read helper with one-byte transfers. The loader changes their private literal after checking both call sites. Other clients keep the original G2 function. Matching direct ID reads are redirected to equivalent resident bytes. The two bytes at 0xa0600000 and 0xa0600004 represent a US Rockwell 33.6 modem, consistent with [Flycast's modem ID implementation](https://github.com/flyinghead/flycast/blob/master/core/hw/modem/modem.cpp). The identity is local and does not confirm Pico presence.
2. The loader discovers the DTE Open, Close and SetEvent table, checks that Open and Close reference the same timer literal, and recovers the Maple context from the original finalizer. It selects the finalizer call at the end of the normal list loop. Other Maple finalizer calls stay intact.
3. The driver uses the original DTE byte callbacks and appends transfers to the game's own Maple list on port D. Hayes and PPP data reach the Pico through this interface. ID reads never wait for Wi-Fi. No G2 DMA, sound register, global interrupt handler or BIOS vector is redirected.
4. The driver is relocated into an aligned portion of the same 3,988-byte modem data region used by the earlier driver. It is live modem data, not general free memory. This assumes the replaced driver owns the region exclusively during play. Original references from other routines remain. Testing must cover any alternate modem path, repeated connection and gameplay.
5. The normal boot trampoline enters the GD-ROM bootstrap. Unlike the AFO-only build, this one leaves the original probe mask unchanged. Watch for a stall or alternate device selection before dialing.

## Limits and validation

This is a selective ID hook and DTE transport replacement. Direct I/O instructions can bypass library calls. Reset at 0xa0600480, the register bank beginning at 0xa0600400, FIFO timing, interrupts and modem DSP behavior are not emulated. Leave the normal expansion hardware in place for the initial comparison. Games using an alternate driver, WinCE, overlays and late-loaded Quake III code are outside this build. A whitelist alone cannot make those paths compatible. A title reaching its network menu does not establish game server availability.

The host checker tests both ID bytes and rejects incorrect widths, addresses, corrupt signatures, wrong input identity, size changes and repeated installation. It limits changes to the selected pointer words and modem block. After a successful installation it emits a complete RAM image to stdout. Keep that private. No game file is needed for compilation.

## Build

Use the openMenu bundle's KOS v2.1.1 toolchain with its five KOS patches including high-density fs_iso9660. Source the KOS environment with Python 3, CMake and sh-elf tools on PATH. The test build used GCC 13.2.0. From this directory in Bash

```sh
cmake -S . -B out -DCMAKE_TOOLCHAIN_FILE="$KOS_BASE/utils/cmake/dreamcast.toolchain.cmake" -DCMAKE_OBJCOPY="$(command -v sh-elf-objcopy)"
cmake --build out
cc -O2 -Wall -Werror -Iout check.c probe.c -o out/check
out/check "$IP_BIN" "$STOCK_BIN" > out/private-ram.bin
mkdir -p out/cdroot
cd out
scramble M2W.BIN cdroot/1ST_READ.BIN
makeip -g M2W_SHARED IP.BIN
mkisofs -C 0,11702 -V M2W_SHARED -G IP.BIN -J -r -l -o boot.iso cdroot
cdi4dc boot.iso Maple2WiFi-Shared-01.cdi
```

Use a matched pair of original IP.BIN and 1ST_READ.BIN for the optional host check. Use raw M2W.BIN with the shared openMenu build. The boot CDI uses the scrambled copy. The generator checks an independent link to verify relocation. The linker reports an RWX segment because the resident code and mutable buffers share a single flat RAM slot.
