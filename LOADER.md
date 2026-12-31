# Dreamcast loader updates

Check the top right of the TV screen. It shows how you started the game and which loader is running. The **Patch source** line tells you where the game patch came from. Those are separate choices. Here the loader started from openMenu and the patch came from the adapter's card.

![Loader 5 in openMenu with More info selected and SD card as the patch source](docs/images/more.png)

## Loader 5 game images

Both the CD-R and openMenu include Loader 5. While you see **Loading...**, a small program on the disc or menu asks the adapter in port D for a newer loader. It can do this offline. The Dreamcast runs the chosen copy in memory before it checks the game. The loader itself doesn't need to stay in memory during play.

| What you have | What to expect |
|---|---|
| The same version on the Pico and boot image | The Dreamcast uses the built-in copy. |
| A newer compatible copy on the Pico | The Dreamcast downloads it from the adapter each time. |

If a new loader won't start, reset and hold **B** on the controller in port A from startup. Release it when you see the bundled version. This works for one launch. A bundled version below the firmware's minimum can start but won't get patches.

### How to check a loader update

Start the same game before and after installing a newer copy on the Pico. Check the version on the TV both times, then repeat while holding **B**. The third launch should show the original version. The disc and menu include Loader 5. To try this, install a version above 5. Installing a loader doesn't add games.

## Update policy

Open Advanced on the LAN and select **Check for game loader updates**. Check the minimum firmware shown for each offer and apply the desired loader. Restart after installation. See [source setup and SD installation](SETTINGS-TEST.md).

The Pico verifies the descriptor with the official or [publisher approved for game loaders](RELEASE-POLICY.md) and checks the packed SHA-256 before committing. It verifies the cached copy again on boot. The Dreamcast trusts the physical adapter for authenticity and checks both hashes itself. Only use a trusted adapter. Missing, incompatible, equal or older releases use the embedded copy. Transfer errors, invalid lengths, hash or decompression errors and a 60-second data timeout also select the embedded copy. A loader that fails after taking control requires a reset and the B override.

### Where the Pico keeps the files

An independent loader uses up to 44 sectors of the patch cache, each with 256 bytes of ownership information and 3,840 data bytes. Its first sector commits last. An interrupted independent replacement can lose the previous cached copy. Factory reset clears these independent records.

With a [coordinated release](FEED-TEST.md#coordinated-release-channel), the last 22 sectors of each 732 KiB firmware bank hold loader data. Up to 22 more sectors per bank come from the patch cache. The bank-specific descriptor binds the sector map to the firmware release and ROM trial version. Each boot verifies the signed descriptor and the compressed image. An independent compatible loader with a higher generation can supersede the bank copy. A factory reset retains the bank copies as firmware dependencies. No VMU or SD space is required. If the old loader and new pair cannot coexist, the update stops before erasing the inactive image.

Keep LD01, LD02 and the embedded recovery path stable for pressed or burned discs. Hold B to use the bundled copy. A known bundled loader below the firmware minimum receives a package miss. Keep the existing disc usable by publishing any newly required stage 2 at a higher release than the old bundled one.

## Publishing stage 2

The small startup program is stage 1. The updatable game loader is stage 2. Both boot methods use the same `STAGE2.BIN`. Follow the [KOS build instructions](BUILD.md) in a separate build directory. Set `M2W_STAGE_RELEASE` to the version you intend to publish. Build the shared target, then the bootstrap. Sign the raw `STAGE2.BIN`. Keep `M2W.BIN` for new menus or discs.

For community releases use the [single publishing command](RELEASE-POLICY.md). These low-level instructions cover legacy loaders. Install Python packages cryptography and lz4. Use a passphrase-protected P-256 PEM key corresponding to the firmware's public key. Keep the private key outside the repository. Example for a new output directory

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
