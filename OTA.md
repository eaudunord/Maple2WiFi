# Update Maple2WiFi over your home network

If you don't use the patch server, the simplest update is to [install the new firmware over USB](README.md#1-install-the-firmware).

Wireless updates require the [paired server](SERVER.md), wireless updates enabled on the adapter and a compatible installation. If you're moving from an older installation that doesn't support switching between Maple2WiFi and Pico2Maple, use USB once.

1. Download the new [Maple2WiFi.uf2](firmware/Maple2WiFi.uf2) into the `firmware` folder on the computer running your server. Keep your existing `paired-patches` folder.
2. Stay at the openMenu game list. Stop the running server with **Ctrl+C**. Restart it with the command below, replacing the example addresses with the computer and adapter addresses.

```sh
python debug_server.py --bind 192.0.2.20 --pico 192.0.2.45 --patches paired-patches --ota firmware
```

3. In a second terminal in the same project folder, request the update.

```sh
python ota_service.py firmware/Maple2WiFi.uf2
```

4. Keep the adapter powered and leave the server running. Wait for the adapter to restart and reconnect before launching a game. If debug logging is enabled, look for `OTA_CONFIRMED` in the server window. A queued request alone does not confirm installation.

This updates Maple2WiFi only. [Pico2Maple updates](DUAL-BOOT.md) use the adapter's settings page. Replace [game patches](patches/packages/README.md) separately on the SD card or server. When a driver requires a newer transport, update the adapter first.

## Optional signed firmware feed

The experimental [PC tool](firmware_feed.py) can fetch compiled firmware from a GitHub tag or commit. It uses the paired server's Python `cryptography` dependency. The feed needs its own trusted Ed25519 public key. A game patch source never authorizes a firmware update. The regular firmware uses the existing paired OTA protocol. The [experimental GitHub build](FEED-TEST.md) can also download directly using a separate signed device index.

### Publish a build

1. Review and commit the public installer at `firmware/Maple2WiFi.uf2` following [BUILD.md](BUILD.md). Keep private bundles, provisioned images and signing keys out of Git. Tag the reviewed commit if desired. Keep old tags intact.
2. Create an encrypted Ed25519 key once, outside the checkout. For example, run these commands in a private directory using OpenSSL. Keep a secure backup of the private key and distribute the public key through a trusted channel independent of the feed.

   ```sh
   openssl genpkey -algorithm ED25519 -aes-256-cbc -out firmware-private.pem
   openssl pkey -in firmware-private.pem -pubout -out firmware-public.pem
   ```

3. Copy [the example](tools/firmware-example.json) to `release.json`. Use either a full `commit` or a simple `tag` such as `fw-v1`. Set a display version and release notes. Increase `generation` for every manifest change. Assign each new firmware build a new integer `release`.
4. From the checkout sign the exact installer for the chosen ref. Substitute your key path. Use a fresh output filename.

   ```sh
   python firmware_feed.py sign release.json firmware/Maple2WiFi.uf2 /private/firmware-private.pem manifest.json
   ```

5. Publish only the signed `manifest.json` at a stable HTTPS URL, for example on a dedicated firmware branch. The tool signs the target, layout, URL, notes, release policy, size and SHA-256. Verify the published feed against the trusted key. Ordinary changes on main leave the selected release unchanged.

For rollback, restore the previous ref, installer, version and release number. Increase the manifest generation, set `rollback` to true and add a short `rollback_reason`. Sign again. Clear the flag and remove the reason for the next forward release. Check settings and game compatibility before downgrading.

### Fetch without installing

Replace the example URL and public key path with trusted values.

```sh
python firmware_feed.py fetch https://example.org/firmware/manifest.json firmware-public.pem build/fw-cache
```

Keep a separate persistent cache per feed. The tool checks the signature, generation, release history, installer digest and dual-boot layout. A new cache has no history to detect an old signed first response. The feed has no automatic install or polling step.

To install after review, use the printed UF2's **parent directory** for `--ota` in step 2 above and the **full printed UF2 path** for `ota_service.py` in step 3. Check for `OTA_CONFIRMED`. The PC verifies the publisher signature. The adapter authenticates its paired server and performs the normal trial boot.
