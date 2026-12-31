# Phantasy Star Online Ver. 2

Pick the [broadband patch](../../../patches/packages/README.md) for your copy of Ver. 2. PAL v1.000, US v1.004 and Japanese v1.014 each need their own file. The patch covers gameplay. It leaves the browser, network setup, maps and account checks alone.

The [trial builder](../RELOAD.md#build-a-network-trial) can pick the region for you. If you're building by hand, start in an empty folder. The commands and memory addresses below are for PAL. For the other releases, pass `--region US` or `--region JP` to `build_pal.py`.

## Build and reproduce

From a private Flycast debug directory, with the DreamSDK SH-4 tools on PATH, set SRC to this source directory and DISC to the original PAL GDI. The builder checks the IP and first executable together. It also checks the first executable separately. No game files are included in the package.

```sh
python "$SRC/build_pal.py" "$DISC"
python "$SRC/flycast_test.py" "$DISC" PSOv2PAL.m2w
```

Use Windows Flycast Debug with disposable saves, Debug.GDBEnabled and Debug.GDBWaitForConnection enabled, GDB port 43967, interpreter mode and NetworkOutput off. The harness stages the package as OpenMenu would, then uses breakpoints to observe the handoff. It invokes the native provider through a separate test entry point after installation. It does not click through the menus.

For the firmware test, run `bash tests/test_direct.sh` in Linux with PICO_SDK_PATH set. Append `wsl.exe --exec /absolute/linux/path/to/build/direct-host/split --maple-peer` to the Python test command on Windows. The fixture sends DHCP Discover and Request through the Dreamcast TX path and supplies the firmware's responses over debugger pipes. It validates the native receive ring, IP, mask, router, DNS and transaction ID. No Internet login is attempted.

## Memory and load order

The primary launcher uses the low 16 KiB itself. MRL1 starts there briefly, restores the original entry and copies the handoff to a temporary 4 KiB page at 0x8cb00000. The boot program's continuation runs it after gameplay loads. It restores the original continuation, checks eight code regions before writing, installs the driver and resumes the normal entry at 0x8c008428. The temporary page has no role after that point. The package leaves IP.BIN untouched.

| PAL address | Bytes | Purpose |
| --- | ---: | --- |
| 0x8c3ceb34 | 148 | Type-4 installer replacing physical open |
| 0x8c3cecec | 300 | Virtual provider |
| 0x8c3cef20 | 1588 | Session state, descriptors and receive buffer |
| 0x8c3cf5a0 | 568 | TX queue and DMA completion helpers inside the old overlay |
| 0x8c3cfb40 | 192 | Request generation |
| 0x8c3cfc48 | 1072 | Replies and Maple finalizer |
| 0xac3d00c0 | 1024 | Uncached DMA response and conversion |
| 0x8c4fb0e4 | 6400 | Existing default PPP rings used as four TX slots |

A first packet can queue while OPEN waits. DATA carries at most 512 bytes per existing poll. A busy sender returns an error, missed acknowledgements repeat the pending request, and 180 failed response checks bring the link down. The diagnostic fixture and its private stack are excluded from the package.

The bundled RX2 packages are 3,424 bytes each. Recompiled section sizes can vary. Use the matching ELF and section binaries for tests. After Maple DMA completes, the driver handles a reply before returning the original status to the game. The next list builder still checks for a late reply. Only the builder counts a missing acknowledgement. This preserves the existing timeout and poll rate.

Hardware timing, title-menu call order and server login still need console verification. The US and Japanese releases have separate Hunter's License requirements. The networking packages leave these checks alone. Preserve regional map tables and the matching IP payload when testing any other image.
