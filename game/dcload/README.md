# Maple2WiFi game boot and standalone dcload

Choose the image for your task. Install the matching Pico firmware first. Keep an existing signed Loader 2 and your patch library.

| Task | File | Startup |
|---|---|---|
| Launch games from openMenu | M2W.BIN | Automatic Pico loader, hold B for bundled recovery |
| Launch original discs | Maple2WiFi-Game.cdi | Same loader selection, then disc swap |
| Upload homebrew over LAN | dcload-ip.cdi | Shows the Dreamcast IP and waits for dc-tool-ip |

The game image reads the signed descriptor and requests up to 1,012 compressed bytes per LD02 page. The current 123,529-byte Loader 2 takes 123 data pages plus one descriptor. Missing data or failed verification selects bundled Loader 1. This fixed read does not change any saved preferences. Package reads use the existing 192-byte format. The selected game driver sets its own framing when it opens its network session. No new patch metadata is required.

## Launch a patched game

Install this kit's UF2 and update the boot disc or openMenu binary for loader and route diagnostics. Keep the signed Loader 2 if already installed. Connect the controller to A and the adapter to D.

1. Keep your working patch source, or use the kit's offline files. With power off, copy the matching .M2W file from M2W to the Pico's FAT32 card under M2W. Back up any same-name file first. PATCHES.json lists the packages. An enabled online source can take precedence. For a local-only test, disable those sources temporarily.
2. For **Quake III Arena US v0.800**, use M2W/E2972C01.M2W. For **Outtrigger US v1.003**, use M2W/304D6A18.M2W. Start in Normal networking for a baseline.
3. **Disc console** — Burn Maple2WiFi-Game.cdi as an image on a CD-R. Boot it, wait for the swap prompt and drive stop, then insert the original game disc.
4. **GDEMU** — Back up Card Manager's tools/openMenu/M2W.BIN and replace it with the kit's root M2W.BIN. Enable Maple2WiFi and regenerate openMenu on the GDEMU card. Highlight the game, press X in Folders view or B in other views, choose Launch with Maple2WiFi and release the buttons.
5. Leave buttons released during bootstrap. Expect Loader 1 or an installed newer loader. Verify the game and patch prompt, press A to apply, then choose Broadband with automatic IP and DNS for either game above. Record the loader version, patch label and first network result. If the prompt is missing, check the disc revision and patch source.

For a second pass, follow the loader update instructions below and repeat with Loader 2. The signed loader is separate from the game packages.

## Debug log

Look for a line like `GAME_STATUS session=1 route=DIRECT loader=2 loader_source=pico`. A successful recovery launch reports loader=1 loader_source=bundled. The bootstrap reports the selected image just before handoff. A missing report leaves the version unknown. Confirm the title screen when testing actual execution.

The route follows the active game connection. DIRECT and VPN can change as you switch lobbies. DCNET indicates a live DCNet tunnel. IDLE means there is no active route and RAW denotes a separate raw dial tunnel. DC_READY and DC_START belong to DCNow. PATCH_BUILD source identifies the patch provider independently.

## Optional standalone bulk transfer test

The bootstrap contains no loopback payload. Build bulk-test.bin with build-probe.py from source, then follow the developer instructions below using bulk-test.bin instead of probe.bin.

The screen lists requested and granted bytes, verified echoes out of 60, retries and measured payload bytes per second per direction. DEF requests the saved default. Each row uses the same application polling loop. The Pico echoes the data locally and timestamps the start and end samples. The rate includes the ending timestamp poll and any retries. This measures Maple round trips, not Wi-Fi or full binary upload speed. Photograph the results and reset to exit.

Configure **Advanced → Maple bulk transfers** and save before launching. The two number fields take multiples of 4 from 128 through 1012 bytes. The default must fit the maximum. The grant applies separately to each direction. Existing games retain their old frame sizes.

| Default | Maximum | App requests | Expected grants for DEF, 128, 256, 512, 768, 1012 |
| ---: | ---: | --- | --- |
| 512 | 1012 | On | 512, 128, 256, 512, 768, 1012 |
| 256 | 768 | On | 256, 128, 256, 512, 768, 768 |
| 512 | 1012 | Off | 512, 512, 512, 512, 512, 512 |

Look for PASS and 360 verified echoes. A clamped request is expected when the maximum is lower or requests are disabled. Watch the retry column as well as the rate. If large frames fail, restore the 512-byte default and cap maximum at 512 for comparison.

For a LAN comparison, run the PC probe below with the default at 512, app requests enabled and maximums of 512, 768 and 1012. The Dreamcast displays the actual grant. Compare several uploads of the same file. The four-block probe is a short functional check.

## Optional developer upload test

1. Back up your SD card and settings. Keep a recovery UF2 handy. Install the kit's Maple2WiFi.uf2 on the Pico 2 W using the existing paired OTA or USB installer. USB installation resets boot selection. Select Normal networking and leave DCNet off.
2. Connect controller A and adapter D. Boot dcload-ip.cdi from its own GDEMU slot or CD-R. No button is required. This image contains no bundled game loader.
3. Wait for the Dreamcast IP on screen. The Pico shows DCLOAD READY. There is no setup step, ten-minute limit or run confirmation. The first valid dc-tool-ip 2.x client on the local subnet selects the upload workstation. Use a trusted private LAN because another local machine can send code while the disc waits. Keep UDP 53535 off router forwarding rules.
4. Replace DC_IP with the displayed Dreamcast address and run the command in the extracted kit directory.

    dc-tool-ip -t DC_IP -n -x probe.bin

The Windows helper checks the bundled probe locally before launching dc-tool-ip. Adjust the SDK path as needed.

    .\Send-Probe.ps1 -Dreamcast DC_IP -DreamSDK E:\DreamSDK

Expect **PASS - HOMEBREW RUNNING** and **4 KiB test pattern verified**. The probe is 5,760 bytes in four 1,440-byte blocks. Execution starts automatically. Reset to return to dcload. B cancels while waiting.

If the tool keeps retrying for 30 seconds, stop it with Ctrl+C. Verify the TV address, same subnet, same PC and router client isolation settings. Record the last TV message, OLED status and last client messages. Omit the PIN.

## Ordinary boot

Hold B at startup for bundled Loader 1. To test offline updates, copy M2W/LOADER.BIN to the same path on the adapter SD card. Install via **Advanced → Dreamcast loader → Install from SD**. This can evict cached patches. After restart, boot the same image without B and look for Loader 2. Wait for the retail disc prompt and drive stop before swapping. Both sample releases have the same game support.

## Scope and implementation

The Maple-only build skips expansion adapter detection. It supports a single flat binary up to 1 MiB at the default 0x0c010000 using 2.x blocks and -n. Only VERS, LBIN, PBIN, DBIN and EXEC are accepted. ELF, console, file service, memory reads, remote reset, GDB, CDFS and general KOS sockets are outside this trial.

The standalone disc requests the Dreamcast LAN address using DC01 and opens a version 11 connection. Only empty polls grant receive credit. The standalone bulk test uses version 10. See BULK.md for the application API. The developer session skips DCNow and forwards UDP only between the selected PC and game port 53535. It closes before executing the homebrew program.

The low-memory image starts at 0x8c004000. Check the map of each build against the stack at 0x8c00f400. The game bootstrap places its bundled header at 0x8c018000 followed by the recovery image at 0x8c018010. Update buffers start at 0x8c300000 and 0x8c400000. Normal handoff disables the dcload console marker. The bootstrap adds no resident game hook.

## Rebuild

Upstream is [KallistiOS dcload-ip](https://gitlab.com/kallistios/dcload-ip) revision a78576cde53220887f38bba68143265b2c66f5a5 by Andrew Kieschnick, Moopthehedgehog and contributors. Preserve upstream COPYING and notices. The adapted target source is included in the kit. The installed SDK checkout stays untouched.

With KOS_CC_BASE set, sh-elf tools on PATH and stage 2 built per BUILD.md, use a new build directory on a path without spaces.

```sh
python game/dcload/prepare.py build/dclan --upstream /path/to/dcload-ip
make -C build/dclan/target-src/dcload -j4
make -C build/dclan/target-src/1st_read loader.bin
python game/dcload/build-probe.py build/dclan
python game/dcload/prepare.py build/dclan --stage build/shared/STAGE2.BIN --release 1
python game/dcload/prepare.py build/dcpass --upstream /path/to/dcload-ip --passthrough
make -C build/dcpass/target-src/dcload -j4
make -C build/dcpass/target-src/1st_read loader.bin
```

The source kit has both prepared trees. Skip the two --upstream invocations when using them. Use build/dcpass/target-src/1st_read/loader.bin alone as the standalone boot binary, scrambled for CDI. Pack retail/M2W.BIN with the scramble, makeip, mkisofs and cdi4dc steps in BUILD.md. Use menu/M2W.BIN unscrambled. See LOADER.md for the signed update format. Run tests/test_direct.sh with PICO_SDK_PATH set for adapter tests.
