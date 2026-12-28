# Phantasy Star Online Ver. 2 PAL hardware trial

This local developer package targets **stock MK-5119350 V1.000**. Use the diagnostic OpenMenu loader, a paired developer package server and BBA-capable Direct firmware. Keep the Pico on port D. The driver uses PSO's Ethernet stack and the existing Maple list. It does not alter the disc, flash ISP settings, configure DNS redirects or replace the separate browser and network settings utility.

## Hardware check

1. Use a backed-up VMU for testing. Leave the physical BBA installed if desired and unplug its network cable to confirm the actual traffic goes through the Pico. Leave the Pico's network connection active.
2. Start the unmodified PAL disc through Maple2WiFi. Check for package ID prefix `5A7CE62F` if a lookup fails. Select **PSO Ver.2 PAL - Maple BBA test** with A. B boots the original.
3. Watch for a short green border as the virtual adapter installs. Enter Online Game with known working PSO server settings. Blue means the driver opened, cyan means the Pico acknowledged it, and red means the response timeout expired. An immediate acknowledgement can make blue too brief to see. Overscan can hide the border.
4. Look for **MAPLE BBA** on the Pico. Check the local log for `BBA_OPEN` and either `BBA_OFFER` and `BBA_ACK` for DHCP or ARP and address selection for static IP. Verify login, lobby entry, disconnect and reconnect. Record the exact error and time if it stops. Keep serial numbers and access keys out of reports.
5. For a second pass, power down fully before changing expansion hardware. The remaining hardware matrix includes a modem, BBA, LAN adapter and empty slot. A return from a separate executable may require a fresh launch.

## Transmit queue trial

The first PAL build reached the server on hardware. On four successive connections the console's first 204-byte TCP payload left 12,814 ms after opening the connection. The server greeting arrived in 101 to 122 ms. The time from opening to payload is consistent with 768 NTSC-rate frames. These are timings at the adapter. The log does not contain failed calls inside the game or TCP sequence numbers.

On stock PAL, the transmit routine at 0x8c3cecec checks the outstanding count against four at 0x8c3ced16. The dispatcher at 0x8c3c8a82 and its caller at 0x8c3c8e26 propagate failure. The first virtual driver returned busy after a single frame. In Flycast the native dispatcher accepted a 54-byte frame then rejected a 258-byte frame submitted before the next Maple poll. These sizes model an ACK and the first payload without TCP options.

The PAL BBA driver borrows the two default PPP rings only for virtual Ethernet. The original communications open routine selects two adjacent 3,200-byte buffers beginning at 0x8c4fb0e4 and 0x8c4fbd64. Its code and literals are checked before installation. The driver refuses to open or write when the modem open flag or any of the four override words is set. A change in ownership cancels further Maple retries. The SCIF and modem routes must retain exclusive ownership when selected.

Four independent 1,600-byte slots each hold a two-byte prefix and a frame of up to 1,514 bytes. The driver masks interrupts during the copy because the caller reuses its staging buffer. A transfer can cross slot boundaries. Retries preserve the exact bytes and retire each slot only once the Pico acknowledges its final byte. Completion means acceptance by the Maple transport, not a TCP acknowledgement. Slot metadata and helper code fit the existing checked BBA overlay. Polling cadence and DMA size are unchanged.

The offline Flycast fixture exercises simultaneous full frames, the fifth-frame busy result, slot reuse while later frames remain queued, byte order through wraparound, guard bytes and a simulated modem takeover. It drives native entry points under debugger control. Live server transitions and later gameplay still require a console test.

For hardware comparison use the same server and settings. Switch ships twice and enter a lobby. Compare each new TCP port's opening TX with the first 204-byte TX using the Pico millisecond timestamps. Also check the initial login sequence, a busy lobby, disconnect and reconnect. A subsequent PAL hardware test found responsive ship and lobby navigation with the revised queue. The mechanism still needs a timed comparison. A remaining pause calls for timing and return-code tracing at the native transmit dispatcher.

## Build and reproduce

From a private Flycast debug directory, with the DreamSDK SH-4 tools on PATH, set SRC to this source directory and DISC to the original PAL GDI. The builder checks the IP and first executable together. It also checks the first executable separately. No game files are included in the package.

```sh
python "$SRC/build_pal.py" "$DISC"
python "$SRC/flycast_test.py" "$DISC" PSOv2PAL.m2w
```

Use Windows Flycast Debug with disposable saves, Debug.GDBEnabled and Debug.GDBWaitForConnection enabled, GDB port 43967, interpreter mode and NetworkOutput off. The harness stages the package as OpenMenu would, then uses breakpoints to observe the handoff. It invokes the native provider through a separate test entry point after installation. It does not click through the menus.

For the firmware test, run `bash tests/test_direct.sh` in Linux with PICO_SDK_PATH set. Append `wsl.exe --exec /absolute/linux/path/to/build/direct-host/split --maple-peer` to the Python test command on Windows. The fixture sends DHCP Discover and Request through the Dreamcast TX path and supplies the firmware's responses over debugger pipes. It validates the native receive ring, IP, mask, router, DNS and transaction ID. No Internet login is attempted.

## Memory and load order

The primary launcher uses the low 16 KiB itself. MRL1 starts there briefly, restores the original entry and copies a 2,848-byte handoff to 0x8cb00000 for the load transition. The boot program's continuation runs it after gameplay loads. It restores the original continuation, checks seven code regions before writing, installs the driver and resumes the normal entry at 0x8c008428. The temporary page has no role after that point. The package leaves IP.BIN untouched.

| PAL address | Bytes | Purpose |
| --- | ---: | --- |
| 0x8c3ceb34 | 168 | Type-4 installer replacing physical open |
| 0x8c3cecec | 300 | Virtual provider |
| 0x8c3cef20 | 1588 | Session state, descriptors and receive buffer |
| 0x8c3cf5a0 | 428 | TX queue helpers inside the old overlay |
| 0x8c3cfb40 | 192 | Request generation |
| 0x8c3cfc48 | 1044 | Replies and Maple finalizer |
| 0xac3d00c0 | 1024 | Uncached DMA response and conversion |
| 0x8c4fb0e4 | 6400 | Existing default PPP rings used as four TX slots |

A first packet can queue while OPEN waits. DATA carries at most 512 bytes per existing poll. A busy sender returns an error, missed acknowledgements repeat the pending request, and 180 failed response checks bring the link down. The diagnostic fixture and its private stack are excluded from the package.

The test image is 3,264 bytes, SHA-256 `036e287c2830e6c7e9493e1c2f8d0d4d3b23393a20a88a84fcee705f589de720`. Hardware timing, title-menu call order and server login still need console verification. The separate US and JP releases require their Hunter's License patch in the user's setup. Neither is served by this PAL profile. Preserve regional map tables and the matching IP payload when testing any other image.
