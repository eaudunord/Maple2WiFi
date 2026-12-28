# Maple2WiFi patch catalog 01

> Historical development notes. Private test files and launch scripts mentioned here are outside the public release. See the [current checkpoint](../../CHECKPOINT.md) for setup, including the downloadable game packages.

Experimental standalone boot disc and paired Pico 2 W Direct firmware by ChatGPT 6.3 Astra. Requires Python 3 on the PC. This build does not change OpenMenu or the game disc.

## Console test

1. Keep a backup of the previous firmware. Flash PRIVATE-Direct-Catalog01.uf2. Use port D for the Pico and A for the controller. Keep the entire private test folder off GitHub. The UF2 contains the Wi-Fi settings and the pairing key.
2. Run Start-Server.cmd on the configured Windows PC. Stop any older listener first. If needed allow UDP 47980 from the Pico on the LAN. No internet port forward is needed for this service. The server logs to logs/ and stays open until Ctrl+C.
3. On a spare GDEMU card, place Maple2WiFi-Catalog01.cdi immediately before the stock game. Start the CDI directly. At the drive prompt advance once to the game. Leave that game selected.
4. Expect Server / revision 5 with explicit browser hangup. The original server reports revision 1. A Pico cache label means the new download failed and the last verified RAM copy was used. Built-in means the firmware default was used. Earlier firmware loses RAM updates on cold boot. The RES1 build below also checks two persistent cache slots. If the Pico is unavailable, network launches are blocked.
5. For ChuChu Rocket! US V1.007 expect Listed / ChuChu game + DreamKey. Press A to launch, or B for normal BIOS boot. Try Homepage, then L, Exit to Game, Yes, twice. Test dialing separately. AFO US and both supported Gundam discs select the shared Katana driver. Existing game port forwards are unchanged.
6. For an unlisted executable, A requests detection and B boots normally. A unique supported library offers an explicit at-your-own-risk A launch or B normal boot. This trial applies only to the main executable. For example, it cannot install the ChuChu browser handoff.
7. Unsupported games offer A normal boot or Y debug boot. Debug mode sends a SCAN record to the Pico and offers an optional one-block report on VMU A1. A continues to the stock BIOS boot. Look for SCAN and PORTD lines in the PC log. The Pico counts valid and incomplete frames and the last command on its own port for about two minutes from the debug request. No G2 register tracing, modem emulation, or game code injection occurs in debug mode. A Pico acknowledgment only confirms local receipt. A missing Pico leaves the VMU option available.

During a failed post-copy transfer a red or orange screen requires a reset. The game disc stays intact. If a transition fails after launching ChuChu, reset and start from the CDI again.

## Server and whitelist

The equivalent manual command from the test folder is

    python -B debug_server.py --bind PC_IP --pico PICO_IP --patches paired-patches

Omit --patches for the original logging-only mode. Restrict the listener to a trusted LAN. Diagnostics are plaintext and may contain private data. The current server takes a snapshot on the first request of each update. Edit paired-patches/whitelist.json and increase the revision before the next launch. To exercise the unlisted prompt, temporarily remove the ChuChu row, keeping a backup outside the served directory. Restore it with another revision increase.

Each row contains the exact 16-character disc identifier from IP.BIN offset 32, the 16-character product and version at offset 64, executable length, eight hexadecimal CRC32 digits, and patch name. Preserve spaces. Up to 32 entries are supported. A changed CRC or disc is unlisted. A mapped game must still pass the library checks. The chuchu profile additionally pins the complete boot header and executable. Use katana for a compatible shared layout. An entry is a mapping and does not establish hardware compatibility.

The paired directory holds katana.bin, play.bin, web.bin, abi.json, whitelist.json and patch.key. Only use trusted SH-4 binaries built for the same addresses, entry points, lengths, relocation tables and state layout. The server checks sizes, identifiers and the manifest. It cannot prove that a replacement respects the ABI. New layouts, different lengths and new patch types require a coordinated rebuild. Never share the key, generated private_update.h, configured firmware or logs.

## Transport

The loader requests UP01 over the KOS Maple queue. The Pico fetches nine 1 KiB chunks using GET1 and PUT1 on the debug host's UDP port. It retries a missing chunk after 250 ms with a total window of about 4.7 seconds. A fresh nonce and HMAC-SHA256 authenticate the complete snapshot. The Pico checks the ABI, count and revision before publishing the inactive bank. It rejects revisions older than the current bank. A trusted server may replace the same revision. The system does not maintain a persistent rollback counter.

The loader reads eight 192-byte whitelist pages and uses its selected CRCs for PS01 transfers. The Pico streams a driver directly to its final location after KOS shutdown. The two ChuChu drivers can be fetched again on executable changes. No PC is required during gameplay. Firmware built without private_update.h retains the earlier behavior.

## Rebuild and checks

Use a fresh KOS CMake build directory with -DM2W_CHUCHU=ON -DM2W_CATALOG=ON and -DM2W_PAIR_DIR set to an absolute private output directory. The build runs patch_service.py to generate the initial files and a random key. Preserve this key across rebuilds. Use a fresh directory to rotate it. Package M2W.BIN using the shared CDI instructions. Build firmware with -DMAPLE_DIRECT=ON and -DM2W_PATCH_DIR pointing to the KOS build directory. Configure that private template using configure.py direct with --template and --debug-host PC_IP. The standard public firmware templates do not contain update keys.

Run python -B tests/test_patch_service.py from the repo for local UDP service tests. From the repo, generate a test snapshot with

    python -B -c "from pathlib import Path; from patch_service import bundle; Path('snapshot.local').write_bytes(bundle(Path('paired-patches')))"

Compile game/shared/catalog_check.c with the generated build directory on the include path. Pass snapshot.local, the original ChuChu IP.BIN and 1ST_READ.BIN from the supported release. Use the default four-entry whitelist. Run stream_check.c as described in CYCLE.md for transfer fault tests.

Flycast used a debugger-staged loader with simulated update replies for listed and unlisted menus. Without a responding Pico the normal BIOS boot reached ChuChu startup. Host tests covered routing, failure fallback, missing signatures, changed payloads and the debug record. Physical Maple exchange, wireless update, debug telemetry and online play need hardware verification.

## Downloadable residents (RES1)

Use the paired Direct or VPN firmware, mounted catalog loader with M2W_DIAGNOSTIC_DIR, and the matching PC service. The PC supports both GET1 (legacy 9 KiB CAT1) and GET2 (32 KiB with a RES1 directory). Start the new service once. It rereads the manifest at the beginning of each new transfer. One connected Pico per service is expected. Keep the pairing key and configured firmware private.

After building a resident with port.bin and port.json as described in [the runtime trials](../runtime/PORTS.md), run this from the server directory, substituting your build directory.

```sh
python -B patch_service.py publish paired-patches /path/to/ps A "Power Smash JP"
```

The publisher verifies the binary digest, records the release and entry fields, checks capacity, writes a content-addressed binary and atomically replaces whitelist.json with a higher revision. Reusing the same disc, executable and button replaces that choice. Buttons A, Y and X are available. B always boots normally. Leave X free on UT for RGB only. Remove a choice by removing its residents row and incrementing revision. Unreferenced binaries are never served. Keep the previous pair of manifest and binaries for rollback. Republish old code at a higher revision to roll back an installed update.

Each resident must follow the existing SH-4 bootstrap ABI. The loader validates the full boot-area CRC, 1ST_READ.BIN length and CRC, original startup pointer, blank IP slot, entry range and payload CRC before redirecting startup. It reads eight directory pages and streams the selected code directly to IP offset 0x4400 in the staged image. No extra whole-resident scratch buffer is needed. This path supports 23 choices, up to 5120 bytes each and 22016 bytes combined including 4-byte padding. Secondary executables remain the resident's responsibility. Changes to the bootstrap ABI, new button behavior or hardware protocols can still require an updated loader or firmware.

CAT1 occupies bytes 0 through 9215. GET2 adds a directory checksum in CAT1 and a 1536-byte RES1 directory at 9216. The 64-byte rows hold nine little-endian words and a zero-terminated 28-byte label. The fields are IP CRC, executable size and CRC, original entry, resident entry, code CRC, length, bundle offset and button number. UP01 operations 11 through 133 use the refresh ticket to fetch 192-byte pages. The server authenticates the entire bundle with the existing paired HMAC scheme. CRC checks detect transfer errors. Only use trusted patches.

The Pico 2 W reserves two 36 KiB slots at flash offsets 0x200000 and 0x209000. An unrecognized nonblank slot is left alone. A changed bundle is verified before writing to the inactive slot. Writes use SDK multicore lockout during loader updates. A final commit page and another authentication check precede cache selection. Unchanged data skips flash writes. The newest valid revision is restored at boot with the matching pairing key and driver ABI. A missing server falls back to cache after the update timeout. PATCH_SAVED indicates a verified persistent copy, including unchanged data. PATCH_RAM indicates a RAM-only result. Offline boot does not provide network connectivity. The original embedded diagnostics remain as first-boot fallback with no downloaded catalog.

Run `python -B tests/test_patch_service.py` for publication, hot reload and UDP loopback. Run `bash tests/test_residents.sh BUILD PAIR` on Linux with the generated loader build and matching paired directory containing residents. The latter tests the Maple page provider, loader and simulated flash. It needs GCC, OpenSSL development files and zlib. Tests use temporary files and do not contact a Pico.
