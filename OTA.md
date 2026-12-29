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
