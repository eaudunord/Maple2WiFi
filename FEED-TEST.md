# Official release channel

Beta 5 uses main to select **v0.5.0-beta.5**, generation 5. The old patch-test branch stays frozen. See [OTA](OTA.md) for upgrade instructions.

| File | Purpose |
|---|---|
| [device.txt](device.txt) | Signed Pico channel pointer on main |
| [firmware/manifest.json](firmware/manifest.json) | Ed25519-signed USB installer metadata and tagged URL |
| [manifest.json](manifest.json) | Audited patches and links to the full catalog, firmware and loader |
| [index.json](index.json) | All 36 package identities, tagged URLs and available hook metadata |
| [loader/manifest.json](loader/manifest.json) | Loader 2 metadata |

The Pico reads [device.txt on main](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/main/device.txt). Its first line is ASCII with a final LF.

```text
M2W2 generation firmware_release rollback app_bytes app_sha256 tag
```

The second line contains the P-256 ECDSA signature over the first line including LF, using SHA-256 and two 32-byte integers in big-endian hex. The pinned device key verifies it before the Pico constructs the tag URL. Use a single tag up to 48 ASCII characters. Start with a letter or digit and use only letters, digits, dots, underscores and hyphens.

Within that tag the Pico requests firmware/<app_sha256>.bin for OTA, loader/loader.idx followed by loader/<compressed_sha256>.lz4 for a loader, or patches/<disc_sha256>.bin for a game. The USB installer and extracted OTA application have different hashes. A game download has a 64-byte signature prefix. Hash the remainder to compare with the .m2w package. The loader and patch signatures are verified independently. A normal commit without a new pointer keeps the same downloads.

## Publishing

1. Build and test the dual installer. Set M2W_FEED_RELEASE in firmware/feed_store.h to the signed release number. Compare both signing identities with the tracked public PEM files. Keep signing keys outside the checkout.
2. Call `tools.release_channel.stage(root, output, config, loader, device, firmware)` from the repository root with an unused output directory, release config, signed loader directory, P-256 signer and Ed25519 signer. See [firmware_feed.py](firmware_feed.py) for configuration fields. Only packages with full audit records appear in the audit manifest. Unknown hook sizes in the broader catalog remain null.
3. Verify the staged files and merge them into the checkout. Keep the named UF2 and raw patches. Check for binary exclusions in Git. Run tests/test_ota.sh with M2W_FEED_SITE set to the checkout and M2W_LOADER set to the signed SD image.
4. Publish the tag and pointer together atomically, or publish and verify the tag before updating main. Never move a published tag. Keep older tags reachable. A firmware downgrade requires a new signed generation, a rollback flag and a reason. To revert only patches, publish a new tag with the desired package set and the current firmware. Loader rollbacks use their own signed generation and flag.
