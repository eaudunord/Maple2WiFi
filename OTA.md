# Update Maple2WiFi

The **firmware** runs on the Pico. The **game loader** runs on the Dreamcast and applies your patch. Sometimes they need to change together. If you see both versions on one **Apply** button, the Pico takes care of both.

## Before you update

Keep the `Maple2WiFi.uf2` from your release package. It includes the game network VPN profiles. If you install a build without those profiles, you may lose access to private game servers. Check the publisher's description first.

## Checking for updates

1. Disconnect from online play. Hold the front button for three seconds, release and open the displayed address on your home network. Enter the PIN.
2. Under **Advanced > Patch sources and updates**, enable the official GitHub entry or a trusted mirror. Save changes and reopen setup.
3. Choose **Check for firmware updates** or **Check for game loader updates**. Look through the offers. Check the source, any warning about going back to an older release and any required firmware version.
4. Choose **Apply** for the release you want. Leave the console at the menu and keep power connected. Wait for the Pico to confirm the write and restart. If it asks you to restart after a loader update, do that now.
5. Reopen **Advanced** and check the versions. Launch a game to see which loader actually ran.

![The Pico has Loader 5 in storage. The last game used the copy included with the disc or menu.](docs/images/updates.png)

**Stored game loader** tells you what's on the adapter. **Last Dreamcast boot** tells you which copy ran last time. If both copies are the same version, seeing **bundled** is normal.

### Install a loader from the card

With power off, copy `M2W/LOADER.BIN` to the same location on the adapter card. Start the console and choose **Advanced > Install from SD**. The Pico checks the signature before installing. Hold **B** when starting the loader to use the built-in copy for one launch.

### Automatic updates

Automatic firmware updates are optional. The Pico checks selected sources in priority order while idle before a game starts. A current valid release ends the check. Coordinated firmware updates include a required loader. Separate loader updates are manual. For LAN mirrors, see the [source guide](SETTINGS-TEST.md).

## What happens if an update fails?

If the download stops or the browser loses contact, check the adapter display before trying again. Reopen setup to see what's installed. A lost connection during restart can look like a failed update.

For a combined update the Pico checks the loader signature, stores it alongside the spare copy of the firmware and downloads the new firmware. It checks both files again before trying them. A failed download or check leaves the current pair selected.

If the new firmware stalls during startup, the Pico can restart with the previous pair. It remembers which update failed so it won't keep trying it automatically. You can retry manually or wait for the publisher to issue a new update.

Trial confirmation checks the loader in flash, the Maple core and network readiness. It cannot confirm that a game runs on a physical Dreamcast. After confirmation, use a new signed rollback publication for a later regression. See [publishing a pair](FEED-TEST.md#coordinated-release-channel).

## Verify a USB download on a PC

Use an independently trusted copy of firmware-public.pem, Python 3.10 or later and the cryptography package.

```sh
python firmware_feed.py fetch https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/main/firmware/manifest.json firmware-public.pem build/fw-cache
```

The tool verifies the signature, installer layout, generation and digest before caching the UF2. Keep a separate persistent cache per feed. The command does not flash a device. See [release channel details](FEED-TEST.md) for publishing and rollback.
