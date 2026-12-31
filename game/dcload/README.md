# Maple2WiFi game boot and standalone dcload

Use one of the first two files to play a game. If you wrote a program and want to send it from your PC, use the third. Install the matching Pico firmware first.

| Task | File | Startup |
|---|---|---|
| Launch games from openMenu | M2W.BIN | Automatic Pico loader, hold B for bundled recovery |
| Launch original discs | Maple2WiFi-Game.cdi | Same loader selection, then disc swap |
| Upload homebrew over LAN | dcload-ip.cdi | Shows the Dreamcast IP and waits for dc-tool-ip |

Both game images include Loader 5. Hold **B** at startup to use that copy even if the Pico has a newer one. The [loader guide](../../LOADER.md) explains which copy runs and how the Dreamcast checks it.

## Launch a patched game

Install the release firmware. Connect the controller to A and the adapter to D.

1. Use an online source or the patches from the release package. With power off, copy the matching .M2W file from M2W to the Pico's FAT32 card under M2W. Back up any same-name file first. The release README lists the files. An enabled online source can take precedence. For a local-only test, disable those sources temporarily.
2. For **Quake III Arena US v0.800**, use M2W/E2972C01.M2W. For **Outtrigger US v1.003**, use M2W/304D6A18.M2W. Start in Normal networking for a baseline.
3. **Disc console** — Burn Maple2WiFi-Game.cdi as an image on a CD-R. Boot it, wait for the swap prompt and drive stop, then insert the original game disc.
4. **GDEMU** — Open `CardManager/GDMENUCardManager.exe`. Enable Maple2WiFi and save openMenu on the GDEMU card. Highlight the game, press X in Folders view or B in other views, choose Launch with Maple2WiFi and release the buttons.
5. Leave buttons released during bootstrap. Expect Loader 5 or an installed newer loader. Verify the game and patch prompt, press A to apply, then start online play. Both patches provide broadband automatically. Leave IP and DNS on automatic. Record the loader version, patch label and first network result. If the prompt is missing, check the disc revision and patch source.

Launch with patch starts selected. Down selects Boot normally, Right moves to More info and Left moves back. Up returns to Launch with patch from either lower option. Confirm with A or Start. More info shows the package name, boot CRC32, patch type and source. Back returns to More info on the launch screen.

![The highlighted choice moves with the red A. Press A or Start to open More info.](../../docs/images/more.png)

### Reading the reply in your own loader

Loader downloads use up to 1,012 compressed bytes per LD02 request. Game patches use 192-byte requests. Neither changes your dcload setting. The game's driver chooses its own size when it connects.

The Pico returns a zero-padded source name in bytes 16 through 47 of the ready response for operation 256. Byte 51 reports 1 for BBA, 2 for modem or 0 for unspecified. This does not change the package or its signature. Older firmware may show Unknown for the source.

## Debug log

Look for a line like `GAME_STATUS session=1 route=DIRECT loader=5 loader_source=bundled`.

| Field | How to read it |
|---|---|
| `loader=5` | The startup program chose Loader 5. Check the TV to confirm it started. If the report is missing, the version is unknown. |
| `loader_source` | `bundled` means the copy on the disc or menu. `pico` means the adapter supplied it. |
| `route` | `DIRECT` and `VPN` can change when you switch lobbies. `DCNET` means a DCNet tunnel is active. `IDLE` means no active connection. `RAW` means a separate raw dial connection. |

Two other log entries can be easy to misread. `DC_READY` and `DC_START` refer to Dreamcast Now. To see who supplied the **patch**, check `source` in `PATCH_BUILD`.

## Standalone upload status and timing

**Maple grant** on the TV is the number of bytes the Pico agreed to send in one transfer. Set it in **Advanced** before you boot the disc. Use 128 through 1,012 in steps of four. An app can ask for its own size. When you exit the app, dcload asks for the address again and redraws the screen.

If the upload slows down, watch for missing blocks. The PC sends bursts of 1,440-byte blocks. The Dreamcast can ask for one missing block at a time in each `DBIN` reply. During recovery, the progress meter counts each block only once and uses the actual length of the final block.

During active uploads the standalone adapter waits for Maple DMA completion and spaces data exchanges by 32 scan-line transitions with a bounded wait. It returns to field pacing after 64 empty polls. Lease checks and controller cancellation remain enabled. This affects only the standalone disc. The host rate includes packet overhead and recovery round trips. It cannot identify the grant.

For a comparison, upload the same large file at 512 and 1012 and record the grant, whether recovery appeared and the dc-tool rate. Reset or return to dcload before the next test. The optional bulk-test.bin checks the application protocol separately. See [BULK.md](BULK.md).

## Optional developer upload test

1. Back up your SD card and settings. Keep a recovery UF2 handy. Install the kit's Maple2WiFi.uf2 on the Pico 2 W using a signed update or the USB installer. USB installation resets boot selection. Select Normal networking and leave DCNet off.
2. Connect controller A and adapter D. Boot dcload-ip.cdi from its own GDEMU slot or CD-R. No button is required. This image contains no bundled game loader.
3. Wait for the Dreamcast IP on screen. The Pico shows DCLOAD READY. There is no setup step, ten-minute limit or run confirmation. The first valid dc-tool-ip 2.x client on the local subnet selects the upload workstation. Use a trusted private LAN because another local machine can send code while the disc waits. Keep UDP 53535 off router forwarding rules.
4. Replace DC_IP with the displayed Dreamcast address and run the command in the extracted kit directory.

    dc-tool-ip -t DC_IP -n -x probe.bin

The Windows helper checks the bundled probe locally before launching dc-tool-ip. Adjust the SDK path as needed.

    .\Send-Probe.ps1 -Dreamcast DC_IP -DreamSDK E:\DreamSDK

Expect **PASS - HOMEBREW RUNNING** and **4 KiB test pattern verified**. The probe is 5,760 bytes in four 1,440-byte blocks. Execution starts automatically. Reset to return to dcload. B cancels while waiting.

If the tool keeps retrying for 30 seconds, stop it with Ctrl+C. Verify the TV address, same subnet, same PC and router client isolation settings. Record the last TV message, OLED status and last client messages. Omit the PIN.

## Ordinary boot

Hold B at startup for bundled Loader 5. An older stored loader is ignored. To try a newer signed release, use Advanced and install from SD or check for game loader updates. Wait for the retail disc prompt and drive stop before swapping.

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
python game/dcload/prepare.py build/dclan --stage build/shared/STAGE2.BIN --release 5
python game/dcload/prepare.py build/dcpass --upstream /path/to/dcload-ip --passthrough
make -C build/dcpass/target-src/dcload -j4
make -C build/dcpass/target-src/1st_read loader.bin
```

The source kit has both prepared trees. Skip the two --upstream invocations when using them. Use build/dcpass/target-src/1st_read/loader.bin alone as the standalone boot binary, scrambled for CDI. Pack retail/M2W.BIN with the scramble, makeip, mkisofs and cdi4dc steps in BUILD.md. Use menu/M2W.BIN unscrambled. See LOADER.md for the signed update format. Run tests/test_direct.sh with PICO_SDK_PATH set for adapter tests.
