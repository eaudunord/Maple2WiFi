# ChuChu Rocket! cycle 01

Experimental RAM loader by ChatGPT 6.3 Astra. This build targets the US MK-51049 V1.007 release only. Use the matching firmware. The private UF2 contains network credentials and must stay private.

## Hardware test

1. Keep the old firmware for rollback. Flash PRIVATE-Direct-ChuChu01.uf2 to the Pico 2 W. Connect it to D and the controller to A. Use a spare VMU if testing saves.
2. On a spare GDEMU card put Maple2WiFi-ChuChu01.cdi in its own slot immediately before the complete stock 19-track game GDI. Boot the CDI directly. At the drive prompt advance once to the game.
3. Expect CRC 83E2CA42 and an unlisted experimental match. Press A to install in RAM. B stops. Y optionally writes a pre-launch report to A1. Leave the game selected from here on.
4. Look for a brief green gameplay border. Select Homepage and look for cyan during browser startup. Skip optional VMU setup and wait for the local ChuChu page. Press L, choose Exit to Game and confirm Yes. Expect the title screen and green again. Repeat without resetting. Borders only last 180 Maple callbacks and may be cropped.
5. After the second return, try online gameplay, disconnect and dial again. Test browser dialing separately. Record the last screen, border and Pico status if anything stalls. The local page alone does not test networking.

Red during boot indicates a failed transfer check. Orange indicates busy DMA or timeout. A red border during a transition indicates a halted check or transfer. Reset and boot the CDI again. An unexpected launcher can fall back to the regular game without hooks. The disc image is never modified.

## Why two drivers

In the stock Flycast trace DreamKey opens maigo.bin during Exit to Game. The lookup returns zero at 0x8c061da0. The caller then invokes BIOS command 3 via 0x8c0000e0 and the game restarts normally. No file needs to be added. That restart loses the hook. Gameplay also overwrites a proposed low RAM resident area.

The gameplay driver occupies the original modem slot starting eight bytes in at 0x8c177ea0. It calls stock cleanup after the game reads SG_DPLDR.BIN, checks the launcher CRC, streams the browser driver to 0x8c00ca00 and arms the handoff. Browser BSS reuses the transfer scratch area. On entry the handoff checks 2_DP.BIN (CRC CEEC9661).

The browser retains the confirmation and file lookup. Only its observed exit caller's vector reference at 0x8c061e24 is redirected in RAM. For command 3 with the expected launcher segments, buffer pointer and handoff intact, the wrapper reuses SG_DPLDR to reload 1ST_READ.BIN. Other cases call the original BIOS service. After checking the reloaded game CRC, the handoff pulls the gameplay driver again. The global BIOS vector stays untouched.

Each driver is streamed directly to its final location and checked before activation. Gameplay uses 2,452 bytes in 13 frames and DreamKey uses 3,304 in 18. Each entry resets transport state. The transition addresses and work words are specific to this release. Other languages, alternate exits and physical DMA timing remain unverified.

## Build and validation

Build game/shared with the SH-4 KOS toolchain and -DM2W_CHUCHU=ON in a fresh build directory. Package M2W.BIN as the boot executable. Configure firmware with -DMAPLE_DIRECT=ON and -DM2W_PATCH_DIR pointing to that absolute build directory containing both patch_frames.h and cycle_frames.h. Rebuild both sides together.

From game/shared, with BUILD pointing to the generated directory, the host integration test uses an extracted stock IP and main executable.

    gcc -DM2W_CYCLE -O2 -Wall -Werror -I"$BUILD" stream_check.c -o checkcycle
    ./checkcycle IP.BIN 1ST_READ.BIN "$BUILD/play.bin" "$BUILD/web.bin"

Flycast completed two consecutive game/browser/game cycles with the first hook installed by debugger and simulated Pico frames at the DMA receive point. The restored gameplay callback ran 867 and 707 times at the two checks. A separate debugger-staged M2W.BIN run stopped on missing Pico replies and reached the title after restarting the receiver with simulated frames. Physical CDI boot, Pico transfers, dialing and PPP still need console validation.

## Browser exit diagnostics

The instrumented overlay changes the browser wire length. Regenerate the loader, paired catalog and Direct firmware together. The ordinary debug server records CHUCHU_EXIT lines even for an offline browser exit. These records use reserved PS01 indices 0xcc000000 through 0xcc00000d and one observed 32-bit value in the hash field. They do not open a modem session. A busy Maple DMA skips the marker. Reply content never controls the check or the boot decision. UDP can lose records. Check both the event id and lost count.

| Stage | Observed word |
| --- | --- |
| ARMED | Browser activation target |
| ENTER | BIOS command, normally 3 |
| REJECT_COMMAND | Unexpected BIOS command |
| REJECT_PREFIX_CRC, REJECT_MIDDLE_CRC, REJECT_SUFFIX_CRC | First mismatched launcher CRC |
| REJECT_TARGET, REJECT_JUMP, REJECT_LOAD | Unexpected handoff target or instruction |
| REJECT_WORK_1544 | Disc buffer pointer, expected 8ced4000 |
| LAUNCH | Last GD-ROM read busy count before reload (revision 4) |
| GAME_CRC | Reloaded executable CRC, expected 83e2ca42 |
| INSTALLED | Gameplay leave callback after driver activation |

Use the L-button Exit to Game action. REJECT records precede the original BIOS path. INSTALLED establishes that the activation call returned. Verify continued execution separately by trying gameplay networking.

## Revision 4 return check

Revision 3 rejected the hardware value 00023c39 at 8c009848 because Flycast had recorded 00000043. The US launcher's sector read routine at 8c009376 loads that address into R14, clears the word at 8c009398 and issues request 17. On status 1 it compares the old count against 01000000, increments it and writes it back at 8c009426. The next read starts from zero. LAUNCH now records this counter without using it to decide whether to boot. Stage 10 remains reserved for older REJECT_WORK_1548 reports.

The launcher CRCs, handoff instructions, target, disc buffer pointer and gameplay CRC still gate the return. The web overlay is padded to the revision 3 size so existing paired revision 3 menus and firmware can fetch the update from the server.

Flycast with debugger-staged gameplay and simulated Maple replies reported 0x43 on L-menu exit. Injecting 0x23c39 at ENTER yielded LAUNCH 00023c39, GAME_CRC 83e2ca42 and INSTALLED 8c1781a4. After the reload the read count was 0x25. The title returned and the gameplay callback ran 653 times. Hardware redial remains unverified.

## Revision 5 line release

DreamKey can stop building Maple lists on Exit to Game. At command 3, while the bus is idle and interrupts are masked, the overlay calls the shared final_close helper before ENTER. The helper stops normal polling and tries the current and next sequence up to three times each, covering an outstanding unacknowledged exchange. It uses the normal CLOSE frame. A missing response cannot block the BIOS fallback indefinitely. The earlier timer close remains the normal path. The browser fits the 3304-byte wire slot, with no change to the gameplay patch or loader ABI.

Flycast with an injected open session and simulated Maple replies sent CLOSE at sequence 65535 and retried at 0 after a missing reply. It accepted the wrapped reply, reloaded the game and reached the title with 735 gameplay callbacks. The host lwIP test separately exercised the same sequence and a final queued byte without further console polling. Verify the complete transition on hardware.

## Shared DTR revision

The hardware result for the prior ChuChu gameplay package confirmed that DTR drop ends the call. Rebuild both legacy overlays and their paired metadata together when using this source. The original fixed lengths above describe earlier builds. The SH-4 GCC 13.2 build now uses 2,772 gameplay bytes and 3,576 browser bytes. The game reuses the overlay transfer DMA area during normal operation. DreamKey stores its staging queues in displaced modem data. Use the current MRL1 package for a patch-server update independent of these legacy overlays.
