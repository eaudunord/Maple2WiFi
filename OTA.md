# Update Maple2WiFi

## Moving to Beta 5

Use the [tagged USB installer](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/tags/v0.5.0-beta.5/firmware/Maple2WiFi.uf2) once when upgrading from the old test channel. Follow the [USB instructions](README.md#1-install-the-firmware). Earlier test builds still check their original branch. The new build migrates the built-in GitHub URL while keeping its priority, enabled state and automatic-update choice. Back up the adapter card first. Import old SD settings explicitly if needed.

## From Beta 5 onward

1. Disconnect from online play. Hold the front button for three seconds, release and open the displayed address on your home network. Enter the PIN.
2. Under **Advanced > Patch sources and updates**, enable the official GitHub entry or a trusted mirror. Save changes and reopen setup.
3. Use **Check for firmware updates** or **Check for game loader updates**. The page checks each enabled source. Review the release, rollback notice and any minimum firmware requirement. Apply your selection and keep power connected. Firmware starts a trial reboot. Restart after an online loader installation.
4. To install a signed loader offline, put M2W/LOADER.BIN on the adapter card and choose **Install from SD**. Hold B at game startup to select bundled recovery.

Automatic firmware updates are optional. The Pico checks selected sources in priority order while idle before a game starts. A current valid release ends the check. Loader installation remains manual. For LAN mirrors, see the [source guide](SETTINGS-TEST.md).

## Verify a USB download on a PC

Use an independently trusted copy of firmware-public.pem, Python 3.10 or later and the cryptography package.

```sh
python firmware_feed.py fetch https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/main/firmware/manifest.json firmware-public.pem build/fw-cache
```

The tool verifies the signature, installer layout, generation and digest before caching the UF2. Keep a separate persistent cache per feed. The command does not flash a device. See [release channel details](FEED-TEST.md) for publishing and rollback.
