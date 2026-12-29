# Maple2WiFi test channel

Experimental Pico 2 W dual-boot build. This channel has one Outtrigger US v1.003 patch and a signed firmware update. Host tests cover the signed files, simulated flash and UI. Physical console testing is pending.

## Try the upgrade

1. Install the [bootstrap UF2](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/patch-test/bootstrap/Maple2WiFi.uf2) once using the existing [paired OTA procedure](OTA.md) or USB installer. Keep your regular USB recovery image handy. USB installation resets boot selection. Use a backup of your card and settings for testing.
2. Connect to your home LAN. With the adapter idle, open setup using the yellow button, visit the displayed address, sign in with the OLED PIN and choose **Advanced**. Online checks require the LAN setup page. The recovery access point has no upstream connection.
3. Enable GitHub. Set **Try first** to GitHub for a direct patch test. Leave both **Automatic Firmware Updates** boxes clear for manual testing. Existing users who allowed local paired OTA should explicitly clear the local checkbox. Save and restart.
4. Return to Advanced and press **Check for updates** under GitHub. Expect generation 2, running build 1, firmware 2 and Outtrigger 1. Approve **Apply Outtrigger patch** and wait for the installed message. The Pico saves the patch in flash. Reopen setup if a game launch interrupts the operation.
5. Check again and approve **Apply firmware**. Keep power connected while the adapter downloads, verifies, restarts and reconnects. Reopen Advanced and check for running build 2. The new firmware keeps these controls. A network failure during the trial boot should trigger the RP2350 fallback. The adapter suppresses repeated automatic attempts for the same staged generation.
6. Launch the US Outtrigger disc with the normal package loader. With optional logging enabled, check the session for `source=github` and build `f9c43c3a9d34`. No PC is needed after installation. The game loader itself still needs to be present.

## Source behavior

GitHub checks and downloads run on the adapter. The official test source is fixed. Use the paired server's IP and pairing key for local development. The priority selector decides which enabled source is tried first for game patches. GitHub serves the approved cached copy. The local source uses GET3 at launch. SD and the existing paired cache remain fallback paths. To isolate the GitHub test disable the local server and remove any SD copy.

Only one firmware source can be automatic. Both boxes can be off. GitHub automatic mode checks at idle before the loader connects and at six-hour intervals while still idle. The local automatic mode accepts queued firmware from the paired server. Local manual check previews the queued application digest. Apply authorizes that digest once. The server must have a queued image for the probe to find. Game patch priority cannot select a firmware source.

**Factory reset** requires login and typing RESET. Boot without an SD card first. The action clears Pico flash network profiles, pairing, VPN settings, managed caches, source settings and dual-boot selection. It preserves both firmware slots, the device key and the vendor image. Reinserted SD settings can become active again. This is a settings reset, not secure media erasure.

## Publisher notes

The test branch is [patch-test](https://github.com/eaudunord/Maple2WiFi/tree/patch-test). Package and firmware metadata are in [manifest.json](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/patch-test/manifest.json) and [firmware/manifest.json](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/patch-test/firmware/manifest.json). A normal push to main has no effect. The PC firmware verifier uses Ed25519. The adapter uses its own pinned P-256 key with the SDK's mbedTLS library. Keep both private keys outside the repository.

[device_feed.py](device_feed.py) projects the two validated manifests into a small [device.txt](https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/patch-test/device.txt) for this test. Its first line is ASCII fields separated by spaces, in this order.

```text
M2W1 generation firmware_release firmware_rollback app_bytes app_sha256 patch_release patch_rollback patch_bytes disc_sha256 patch_sha256
```

The second line is hex r then s, each 32 bytes, for ECDSA P-256 with SHA-256 over the first line including LF. The app is the validated trial image extracted by ota_service before applying the device-specific ROM version counter. The adapter verifies the original app from flash before writing the bootable header. Firmware and patch blobs use their digest as filename. Publish blobs before advancing the manifests. A downgrade requires a higher generation and the matching rollback bit. This test format accepts one patch of up to 8192 bytes. It has no arbitrary remote URL editor.

Build the tagged source normally for build 2. Configure CMake with `-DM2W_FEED_BOOTSTRAP=ON` to identify a test client as build 1. For a subsequent release change M2W_FEED_RELEASE in firmware/feed_store.h to match its signed release number. Keep old artifacts available. Never deliver the original pre-channel UF2 as a rollback if retaining the Advanced controls is required.
