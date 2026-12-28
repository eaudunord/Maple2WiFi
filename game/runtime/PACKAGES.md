# Developer packages

See the [checkpoint guide](../../CHECKPOINT.md) for ready-made bundles and a private server. The GUI limits below apply to initial executable edits. The [WinCE builder](WINCE.md) and [resident builder](RELOAD.md) are separate workflows.

This experimental path is independent of the revision 11 networking catalog. It requires the package-aware M2W.BIN, a paired Direct or VPN build and an updated debug server or a prepared microSD card. The loader discovers support during the regular catalog handshake. Older combinations continue to use their existing options.

## Create a package

In the modified Universal Dreamcast Patcher, open Build Patch and select the original and modified GDI descriptors. Enable **Export Maple2WiFi bundle (.m2w)** before selecting the output. Choose a descriptive ASCII filename of 1 to 47 characters before the extension. The filename becomes the launch label. Leave IP.BIN customization off. Use Build Patch. The result dialog shows the SD filename.

* Use a Katana GD-ROM with a root 1ST_READ.BIN, 3,988 bytes to 6 MiB. Keep its original size, position and track layout. Change data only inside that file. The exporter compares the other track bytes, including audio and boot sectors. Changed raw Mode 1 sectors can have regenerated check bytes. It does not validate sector parity.
* Rebuilt filesystems, external assets, browser executables, track changes, altered IP.BIN, CHD and CUE input and size changes are outside this format. Keep using DCP for those. A repacked image may be rejected even if the intended edit is compatible. The screen checks where bytes changed. It cannot establish that modified code behaves correctly.
* Each package contains up to 32 KiB including the header and eight bytes per contiguous run of changes. Only one developer package can be active for a given source identity. Other games can have their own packages at the same time. A developer launch replaces the normal patch selection for that boot. No automatic stacking with the networking resident.

## Test

1. Update the paired firmware, restart the updated PC server and regenerate the OpenMenu card menu once with Maple2WiFi enabled. Keep a backup of the original card. The USB installer and OTA queue use the same configured image.
2. For PC testing, put the file in `paired-patches/packages` directly under the active server directory. No whitelist edit or server restart is needed between edits. Move the previous file for that exact source out of the directory or overwrite it atomically. Duplicate matches are rejected.
3. For offline testing, copy the bundle to the **Pico2Maple** FAT32 card under `M2W/XXXXXXXX.M2W`. Replace XXXXXXXX with the eight hex digits shown by the patcher. The firmware uses SPI1 on GPIO 10 to 13 and reads SD v2 cards only. Power down before changing cards. The PC package takes priority. A missing PC package or timeout allows the SD fallback. The loader verifies the full 256-bit identity even when the short filename matches. Only install trusted files. The SD card is a local trust source and carries no publisher signatures.
4. Launch the original game through Maple2WiFi. A runs the package, Y continues to the existing choices and B boots normally. A bad transfer or output digest must never be used to launch the staged game. Keep the source disc unchanged.
5. For the low-memory Power Smash trial choose the Power Smash JP low RAM package. Test gameplay, browser, return and gameplay reconnect with the BBA installed. The regular resident remains available via Y. Avoid DCLOAD and titles relying on low RAM for persistence in this trial.

## Format and implementation

See [Authoring hooks and reloadable patches](AUTHORING.md) for the current loader contract, a Daytona example and the proposed recipe format.

All header and edit integers are unsigned little-endian 32-bit values. The first 128 bytes contain four magic bytes, executable size, exact package size, edit count or entry offset, SHA-256 of the original 32 KiB IP.BIN followed by the original executable, output SHA-256 and a 48-byte NUL-padded printable label.

* MWP1 contains sorted (offset, length, replacement bytes) records. The loader checks bounds, rejects overlaps and verifies SHA-256 of the resulting executable before handoff. There is no resident for these edits. A later disc reload will replace them.
* MRL1 contains a native resident with its own SHA-256. Its entry offset is relative to 0x8c004000. The loader clears the 16 KiB staging prefix, copies the resident there, updates the startup literal and changes the destination for the final copy. The game retains the stock stack floor. Build with `python game/runtime/low_trial.py <ps-build-directory> <stock.gdi> PowerSmash.m2w "Power Smash JP low RAM"` with the SH compiler tools on PATH. The separate [experimental MRL1 builder](RELOAD.md) tests multiple executables in this layout. Its capabilities do not extend the GUI exporter.
* The loader sends its source digest with UP01 operation 256. GET3 requests from the Pico bind the nonce, source digest and 32 KiB padded response to the pairing key. The server holds one snapshot for the transfer. The inactive catalog buffer is reused until the next refresh. Operations 257 onward return 192-byte pages. Only the selected package crosses Maple. Existing CAT1 and RES1 updates still operate separately.

The SD-enabled builds also cache authenticated GET3 results in onboard flash. An unavailable server allows a local card package, then a verified flash result. An explicit server miss prevents serving a stale flash copy for that request. Loose card files are never copied into the trusted cache. See SD-CONFIG.md for cardless pairing. Runtime file overlay and automatic patch merging are outside this format. SD storage is optional. PC package transfers and staging have been exercised locally. Physical SD timing and full console networking require hardware verification.
