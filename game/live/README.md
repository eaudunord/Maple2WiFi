# Alien Front Online US • Live MMU 01

ChatGPT 6.3 Astra developed this experimental Maple2WiFi build. Use the
original US MK-51171 V1.000 five-track GDI. Keep generated images private.

## Dreamcast hardware results

The tester reported two successful openMenu boots on a Dreamcast. Both
showed the green border and got online through the Pico. The second boot
used **no physical modem**. This confirms that Live MMU 01 can get AFO
online without the modem installed. Green indicates that the self-check
passed and at least two game ID calls succeeded.

The DTE hook still carries network data. These separate boots leave
same-session redial, joining a match and hosting unverified for this build.

## Dreamcast test

1. Use a spare GDEMU card. Copy the supplied openMenu folder **01** to the
   root. Keep a backup of any existing menu. This menu lists only AFO.
2. Put the original game in **02** with the descriptor named **disc.gdi**.
   Leave the track names unchanged. Skip this step if your original AFO
   test card already has the stock game in 02. No DCP or boot CDI is needed.
3. Controller in A, configured Maple2WiFi in D. Keep your working firmware.
   Launch AFO normally. Look for **Live MMU 01 verified. Launching AFO...**
   This message verifies the RAM image only.
4. Watch the screen border during startup. Green means the two self-check
   reads passed and at least two game ID calls succeeded. Amber means the
   self-check passed but the game probe has yet to finish. Red means the
   self-check failed. The border is temporary and may be cropped completely
   on CRTs or by video converters. Record the first few seconds if possible.
5. Confirm title screen and controls, then try Online. Check PPP, lobby,
   joining a game, disconnecting and dialing again. If anything stalls,
   report the last screen, border color if visible and Pico display.
   Reset and restore the previous 01 to roll back. The original game stays intact.

## What runs

The existing openMenu boot path starts M2W.BIN and queues stock AFO.
The loader verifies the disc identity, size and executable CRC, changes
the staged RAM copy and checks its resulting CRC before launch.
The original probe mask is unchanged. A private G2 reader pointer at
file offset 1eaa84 now routes the two single-byte requests through a P1
wrapper. It converts A0600004 and A0600000 to P3, handles the resulting
miss at VBR+400, and returns 10 and 02 respectively. A separate country
byte pointer at 1fb598 uses the same fixed country value directly.

The window masks normal interrupts, handles bank 1 callers, rejects BL,
active translation or a valid UTLB slot 63, and temporarily installs a
nonidentity mapping in that slot. No global TLB flush. Only the wrapper's
known byte load can complete through the miss handler. The window restores
the slot, VBR, MMUCR, PTEH, EXPEVT, SPC, SSR and SR. It does not preserve
all exception diagnostics such as TEA. It assumes normal thread context
and no conflicting pre-existing mappings for the P3 IDs.

This is an AFO-specific hybrid. It still uses the DTE table at 1e4344
and Maple finalizer pointer at 1feb64 for traffic. Tick 30 runs a separate
two-read test. The resident bytes occupy the previous modem block
[2306b8,23164c), linked at 8c2406c0. RX and TX rings each shrink from
512 to 256 bytes to fit. Sustained throughput and redial need testing.
It does not intercept arbitrary P2 reads, writes or G2 DMA.

## Reproduction

From a new empty private directory, set LIVE to this source folder,
STOCK to the extracted executable, TOOLCHAIN to your KallistiOS CMake
toolchain, and ORIGINAL_MENU to the previous AFO-only 01 folder.
Use Python 3, sh-elf tools, KOS, CMake and Ninja.

```sh
python "$LIVE/build.py" "$STOCK" "$TOOLCHAIN"
python "$LIVE/menu.py" "$ORIGINAL_MENU" kosbuild/M2W.BIN 01
python "$LIVE/fixture.py" "$ORIGINAL_GDI" kosbuild/M2W.BIN flycast-test
```

The optional final command takes the original descriptor. Its private
Flycast fixture puts the loader in the original boot extent and makes
the unmodified stock executable available as 2ND_READ.BIN. That alternate
path requires the original IP.BIN CRC and the same stock game check.
The fixture is emulator-only and does not rebuild raw-sector ECC.
Do not distribute it or use it on the card.

## Verification

Flycast 36c975e39, interpreter, real BIOS, debugger attached after boot.
Two boots through the test disc produced four handled misses, two game
requests, self-check 1, VBR 8c00f400 before and after and MMUCR zero
before and after. The Maple list counters advanced 359 → 529 → 705 and
382 → 472 → 585. The last requested border color was 00ff00.
The Flycast fixture substitutes for the GDEMU queue. The green border
and online connections were observed separately on hardware.

Read 14 little-endian words at _trace (8c2407fc for this build) for
miss count, last TEA, pre VBR/MMUCR, post VBR/MMUCR, ticks, self-check,
successful probe calls, incoming SR, UTLB address, initial MMUCR,
saved border and last color. Attaching during a fault can stop Flycast
before the guest handles it.

| Artifact | SHA-256 |
| --- | --- |
| Stock | d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b |
| Staged executable | 06d7abae1bdd54beb9992e27d1d62e3a323518a4d9ecf85ad914fb1d14949e1d |
| Tested M2W.BIN | 5e3ee54d64540205ee31380d36b727336230c61bba27352d279c4778f990eec8 |
