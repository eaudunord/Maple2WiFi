# Update Maple2WiFi

See [independent releases and dependencies](RELEASE-POLICY.md) for the current development firmware, source permissions and semantic versions.

## Moving to 0.9.0-beta.2

Use the [tagged USB installer](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/tags/v0.9.0-beta.2/firmware/Maple2WiFi.uf2) once when upgrading from public Beta 5 or the old test channel. Use the new boot images with bundled Loader 5. If keeping older media, install M2W/LOADER.BIN through Advanced after the USB upgrade. Follow the [USB instructions](README.md#1-install-the-firmware). Earlier test builds still check their original branch. The new build migrates the built-in GitHub URL while keeping its priority, enabled state and automatic-update choice. Back up the adapter card first. Import old SD settings explicitly if needed.

## Checking for updates

1. Disconnect from online play. Hold the front button for three seconds, release and open the displayed address on your home network. Enter the PIN.
2. Under **Advanced > Patch sources and updates**, enable the official GitHub entry or a trusted mirror. Save changes and reopen setup.
3. Use **Check for firmware updates** or **Check for game loader updates**. The page checks each enabled source. Review the release, rollback notice and any minimum firmware requirement. Apply your selection and keep power connected. Firmware starts a trial reboot. Restart after an online loader installation.
4. To install a signed loader offline, put M2W/LOADER.BIN on the adapter card and choose **Install from SD**. Hold B at game startup to select bundled recovery.

Automatic firmware updates are optional. The Pico checks selected sources in priority order while idle before a game starts. A current valid release ends the check. Coordinated firmware updates include a required loader. Separate loader updates are manual. For LAN mirrors, see the [source guide](SETTINGS-TEST.md).

## Coordinated updates in development firmware

Install a build that understands the M2W3 channel before switching a source to it. Published Beta 5 cannot read M2W3. A firmware-only bridge can still be published on M2W2 or installed by USB. The local test bridge identifies as release 5 and cannot upgrade to another release 5.

When the firmware requires a loader, Advanced shows both release numbers on one Apply button. Automatic firmware updates also fetch the required loader from the selected source. Loader-only updates stay manual. Keep power connected and the Dreamcast idle until the Pico finishes its trial boot.

The Pico verifies the signed loader index, stages the loader in space owned by the inactive firmware bank, downloads firmware and checks both files again before making the trial bootable. If any step fails, the running pair remains selected. If the new firmware fails its startup checks, the ROM watchdog can return to the previous bank. The Pico remembers a failed trial generation so automatic checks do not repeatedly reboot into it. A manual retry or a new signed generation can try again.

Trial confirmation checks the loader in flash, the Maple core and network readiness. It cannot confirm that a game runs on a physical Dreamcast. After confirmation, use a new signed rollback publication for a later regression. See [publishing a pair](FEED-TEST.md#coordinated-release-channel).

## Verify a USB download on a PC

Use an independently trusted copy of firmware-public.pem, Python 3.10 or later and the cryptography package.

```sh
python firmware_feed.py fetch https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/main/firmware/manifest.json firmware-public.pem build/fw-cache
```

The tool verifies the signature, installer layout, generation and digest before caching the UF2. Keep a separate persistent cache per feed. The command does not flash a device. See [release channel details](FEED-TEST.md) for publishing and rollback.
