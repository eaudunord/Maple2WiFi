# Dreamcast loader updates

The retail CD-R and openMenu each start a small bootstrap (stage 1) with a working loader (stage 2) embedded in it. The bootstrap asks the Pico in port D for a newer copy at each launch. It runs the selected copy in Dreamcast RAM before the disc swap or game identification. The Pico can serve it offline. No loader code needs to stay resident in the game.

## Test the local build

1. Back up your SD card and settings. Install the supplied Maple2WiFi.uf2 on a Pico 2 W using paired OTA or the existing USB installer. USB installation resets boot selection. This test uses firmware build 3. Keep a recovery UF2 handy.
2. Burn Maple2WiFi-Bootstrap.cdi as a disc image, or copy M2W.BIN to Card Manager's tools/openMenu directory and regenerate the menu. Older single-stage discs and menus need this one-time replacement. Use controller A and adapter D.
3. Before installing the update, check for **Loader 1**. On CD-R, keep the boot disc inserted until the loader asks for the original game and the drive stops.
4. With the adapter powered down, copy M2W/LOADER.BIN from the kit to the same path on its SD card. Power up, open setup with the front button and sign in using the displayed PIN. With the adapter idle select **Advanced → Dreamcast loader → Install from SD**. Confirm, keep power connected and watch the OLED for the result and restart. This can evict local cached patches. SD installation is explicit. The file can be removed after installation.
5. Boot the same disc or menu again. Expect transfer progress and **Loader 2**. Hold **B** on controller A from startup to force **Loader 1** for one launch. Release B before continuing. Both releases use the same game support in this test. A loader update by itself adds no game packages.

No GitHub loader publication is required for the SD test. The existing GitHub firmware and patch feed has its own generation. A newer local firmware can still fetch its patches while declining an older firmware without a rollback instruction.

## Update policy

On build 5, open Advanced on the LAN and select **Check for game loader updates**. Check the minimum firmware shown for each offer and apply the desired loader. Restart after installation. See [source setup and SD installation](SETTINGS-TEST.md).

The Pico verifies the descriptor with the firmware's pinned P-256 public key and checks the packed SHA-256 before committing. It verifies the cached copy again on boot. The Dreamcast trusts the physical adapter for authenticity and checks both hashes itself. Only use a trusted adapter. Missing, incompatible, equal or older releases use the embedded copy. Transfer errors, invalid lengths, hash or decompression errors and a 60-second data timeout also select the embedded copy. A loader that fails after taking control requires a reset and the B override.

The Pico uses up to 44 sectors of the paired patch cache, each with 256 bytes of ownership information and 3,840 data bytes. The first sector commits last. An interrupted in-place replacement can lose the previous cached loader. The embedded copy stays usable. Factory reset removes cached loader records. Neither install path needs VMU storage.

## Publishing stage 2

Use the [KOS build](BUILD.md) with a separate build directory and `-DM2W_STAGE_RELEASE=2` for release 2. Build the shared target and then the bootstrap target to produce STAGE2.BIN. Both launch modes use the same stage 2. Publish this raw image through the signing tool. Keep M2W.BIN for new discs or menus.

Install Python packages cryptography and lz4. Use a passphrase-protected P-256 PEM key corresponding to the firmware's public key. Keep the private key outside the repository. Example for a new output directory

```sh
python loader_feed.py build/update/STAGE2.BIN build/site/loader --generation 1 --release 2 --key /private/loader.pem
```

Upload the digest-named .lz4 file first, then publish manifest.json and loader.idx in loader/ under the configured feed root. Keep older blobs for rollback. The JSON is the readable audit copy. The Pico consumes the signed binary index and derives the blob name from its digest. LOADER.BIN combines the index and blob for SD.

Increment generation for each publication. Increment release when changing the executable. To roll back, publish the previous image with its original release, a higher generation and `--rollback`. The bootstrap always prefers its bundled copy over an equal or lower release. Keep the version argument and the stage 2 build version identical.

## Wire format

Maple command 0x80 uses three big-endian words containing ASCII LD01, page number and a request ticket. The 208-byte reply begins with 33 e0 c0 81, LD01, the echoed ticket and the page number. The remaining 192 bytes contain the descriptor for page zero, then packed data for pages 1 onward. Ignore padding on the last page. An empty descriptor means no update.

The automatic Maple2WiFi game image uses LD01 for the descriptor and LD02 for data. An LD02 request uses the same three words with a one-based page number. The 1024-byte response starts with ff e0 c0 81, LD02 and the echoed page number. Its remaining 1012 bytes start at packed offset (page - 1) * 1012 and end with zero padding if needed. Only the declared packed bytes enter the hash. Page zero and out-of-range requests get no LD02 reply. The bootstrap retries missing or mismatched responses up to three attempts, then selects bundled recovery. This path leaves the flash format, game patch page size and network driver negotiation unchanged.

| Offset | Bytes | Contents |
| --- | --- | --- |
| 0 | 8 | ASCII M2WLD001 |
| 8 | 24 | Six little-endian uint32 values for generation, release, rollback (0 or 1), packed bytes, image bytes and mode marker offset |
| 32 | 32 | SHA-256 of the raw LZ4 block |
| 64 | 32 | SHA-256 of STAGE2.BIN |
| 96 | 32 | Zero |
| 128 | 64 | ECDSA P-256 over SHA-256 of bytes 0–127, with r and s each 32 bytes big-endian |

The packed limit is 168,960 bytes. Stage 2 must be word aligned, from 1,024 to 1,048,576 bytes, and contain one aligned M2WMODE1 marker followed by a zero word. After verification the bootstrap sets this word to 1 for retail or leaves it zero for openMenu and starts the image with KOS arch_exec. Future stage 2 builds must retain this contract to work with existing discs.

For host coverage, set M2W_LOADER to the absolute path of a signed LOADER.BIN when running tests/test_ota.sh with the Pico SDK. The test checks storage, rejected writes, page reconstruction, unpacking, both modes and corruption fallback.
