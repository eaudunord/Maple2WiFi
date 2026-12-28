# Wireless firmware updates for paired Pico 2 W adapters

The diagnostic Direct and VPN builds can update over Wi-Fi or the supported USB Ethernet connection. The adapter pulls updates from its configured debug PC over UDP 47980. Leave the console in OpenMenu, outside a game or patch download. Allow the OLED to finish and the adapter to restart before launching anything.

## First installation

1. Install Python's `cryptography` package on the debug PC with `python -m pip install cryptography` if needed. Regular patch and logging modes still work without it.
2. Start the debug server with the usual `--bind`, `--pico` and `--patches` arguments and add `--ota FOLDER`. Choose a private folder containing configured installer UF2s. The server accepts requests only from the selected Pico IP.
3. Use BOOTSEL over USB once to copy a **partitioned installer** made by `ota_package.py`. A standard single-image firmware cannot receive these updates. Check for `OTA_BOOT` in the PC log. `OTA_DISABLED` means the board did not validate the layout or initialize OTA.

## Subsequent updates

Place the new paired installer in the OTA folder. Run `python ota_service.py FOLDER/PRIVATE-Direct.uf2` or select the VPN image instead. The server picks up the one-shot request without restarting. No update is queued merely by starting the server. Remove the `ota-request` file to cancel before transfer. Replacing the queued file requires queueing it again.

An idle device checks about every 10 seconds after network startup. Expect `OTA_START`, OLED writing progress, verification, a reboot and `OTA_CONFIRMED`. If activity interrupts the transfer before verification, the server can offer it again when idle. The queue clears before trial boot to avoid repeating a failing image. If the trial cannot start the Maple flash lockout handler and obtain a LAN address before the ROM deadline, the board should revert to the prior slot. A working VPN or internet connection is not required for confirmation. A later gameplay failure does not cause automatic rollback. Requeue a known working installer to switch back.

Use stable power. The initial USB installation changes the flash layout and has no previous A/B slot for fallback. Keep a known working USB image for recovery. The OTA protocol does not update the partition table, change pairing keys or migrate settings. Use only images from a trusted build. Keep the UF2s, profiles and pairing data private. The server can authorize firmware, so protect the PC and do not forward its UDP port.

## Build and verification

Build the paired Direct target with `-DM2W_OTA=ON`, `-DMAPLE_DIRECT=ON` and the paired `M2W_PATCH_DIR`. For VPN, also follow [the VPN guide](VPN.md). Configure the resulting application UF2 with the existing settings before packaging. The raw application is marked for a trial boot and must not be used as the first USB install.

Run `python ota_package.py configured.uf2 installer.uf2` with picotool 2.3 on PATH or pass `--picotool PATH`. The installer uses a partition table and a normal-boot image in slot A. The server extracts the application alone, enables the RP2350 trial bit and sets a version one greater than the running version. This also allows switching builds without relying on file timestamps.

The two 1016 KiB slots start at physical offsets 0x2000 and 0x100000. The existing patch cache starts at 0x200000. OTA uses physical flash addresses for verification and cache access. The firmware checks both partition locations and the running slot before accepting writes. It keeps sector zero out of flash until it verifies the body and receives the server's final acknowledgement.

The pairing key and exact Wi-Fi, DNS, LAN, AFO and debug settings derive separate request and content keys using HMAC-SHA256. The server checks authenticated requests and returns AES-256-GCM encrypted chunks bound to the transfer nonce, running version, image digest and block number. The Pico checks the SHA-256 digest against flash readback. This protects LAN delivery. It does not enable hardware secure boot.

Run `bash tests/test_ota.sh` with PICO_SDK_PATH set for the simulated flash test. It uses the SDK mbedTLS library and Python server. Real boot-ROM selection, power interruption, wireless transfer and OLED behavior require hardware validation.

The boot sequence follows Raspberry Pi's [RP2350 OTA example](https://github.com/raspberrypi/pico-examples/tree/master/pico_w/wifi/ota_update).
