# Official release channel

See [Add a source or publish your own](RELEASE-POLICY.md) for the URL setup workflow and readable dependency examples on development firmware.

The 0.9.0-beta.2 channel uses **v0.9.0-beta.2**, generation 11, with the M2W3 pair format and Loader 5. Upgrade from public Beta 5 by USB. The old patch-test branch stays frozen. See [OTA](OTA.md) for upgrade instructions.

| File | Purpose |
|---|---|
| [device.txt](device.txt) | Signed Pico channel pointer on main |
| [firmware/manifest.json](firmware/manifest.json) | Ed25519-signed USB installer metadata and tagged URL |
| [manifest.json](manifest.json) | Audited patches and links to the full catalog, firmware and loader |
| [index.json](index.json) | All 36 package identities, tagged URLs and available hook metadata |
| [loader/manifest.json](loader/manifest.json) | Loader 5 metadata |

The Pico reads [device.txt on main](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/main/device.txt). Its first line is ASCII with a final LF. The earlier firmware-only format follows. See the M2W3 section below for this release.

```text
M2W2 generation firmware_release rollback app_bytes app_sha256 tag
```

The second line contains the P-256 ECDSA signature over the first line including LF, using SHA-256 and two 32-byte integers in big-endian hex. The pinned device key verifies it before the Pico constructs the tag URL. Use a single tag up to 48 ASCII characters. Start with a letter or digit and use only letters, digits, dots, underscores and hyphens.

Within that tag the Pico requests firmware/<app_sha256>.bin for OTA, loader/loader.idx followed by loader/<compressed_sha256>.lz4 for a loader, or patches/<disc_sha256>.bin for a game. The USB installer and extracted OTA application have different hashes. A game download has a 64-byte signature prefix. Hash the remainder to compare with the .m2w package. The loader and patch signatures are verified independently. A normal commit without a new pointer keeps the same downloads.

## Coordinated release channel

Publish a firmware-only M2W2 bridge first. Older devices cannot parse an M2W3 pointer and will need USB provisioning if they miss the bridge. Keep the original LD01 and LD02 bootstrap protocol so the disc and openMenu continue to fetch stage 2 offline.

Build a dependent release with e.g. `M2W_RELEASE=6 M2W_MIN_LOADER=5 bash firmware/build.sh`. The min-size build retains speed optimization on the Maple send and receive loops. The firmware application must fit in 644 KiB. Set `minimum_loader` and `recommended_loader` in the signed firmware configuration to positive release numbers. The latter identifies the exact loader to stage and must be at least the minimum. Include its signed index and compressed file at the usual paths. A loader can require the target firmware even if the running release is older.

```text
M2W3 generation firmware_release rollback app_bytes app_sha256 minimum_loader recommended_loader loader_idx_sha256 tag
```

The signature covers the entire first line, including LF, using the same format as M2W2. The SHA-256 of the complete signed 192-byte loader.idx pins the exact descriptor, which in turn authenticates the packed payload. The official source uses the signed tag for all three objects. LAN mirrors serve the same files under their configured base URL. The publisher checks the firmware build marker and loader metadata. Omit both loader fields for a firmware-only build with a zero compiled minimum.

For an intentional downgrade publish a higher channel generation with rollback set, the original firmware bytes, and a compatible loader. If lowering the loader release, sign a higher loader generation with its own rollback flag. Never reuse a release number for changed executable bytes. A physical disc continues to prefer its bundled loader over an equal or older Pico copy.

For the host integration test build a fixture using firmware 6 and minimum loader 2. Run `python tests/pair_fixture.py dist/Maple2WiFi.uf2 build/pair-fixture` and set `M2W_PAIR_SITE` to that directory's absolute path when running tests/test_ota.sh. The fixture uses disposable keys and a copy of the release 2 descriptor with a firmware 6 dependency. It is for simulated flash only. Keep the fixture off production feeds.

## Publishing

1. Build and test the dual installer. Set M2W_FEED_RELEASE in firmware/feed_store.h to the signed release number. Compare both signing identities with the tracked public PEM files. Keep signing keys outside the checkout.
2. Call `tools.release_channel.stage(root, output, config, loader, device, firmware)` from the repository root with an unused output directory, release config, signed loader directory, P-256 signer and Ed25519 signer. See [firmware_feed.py](firmware_feed.py) for configuration fields. Only packages with full audit records appear in the audit manifest. Unknown hook sizes in the broader catalog remain null.
3. Verify the staged files and merge them into the checkout. Keep the named UF2 and raw patches. Check for binary exclusions in Git. Run tests/test_ota.sh with M2W_FEED_SITE set to the checkout and M2W_LOADER set to the signed SD image.
4. Publish the tag and pointer together atomically, or publish and verify the tag before updating main. Never move a published tag. Keep older tags reachable. A firmware downgrade requires a new signed generation, a rollback flag and a reason. To revert only patches, publish a new tag with the desired package set and the current firmware. Loader rollbacks use their own signed generation and flag.
