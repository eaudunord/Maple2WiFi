# Maple2WiFi with optional Pico2Maple boot

Built for Pico2Maple with a 4 MiB Pico 2 W and a front switch from GP8 to ground. This is a private hardware trial. The host tests cover installation, selection and OTA. The RP2350 ROM handoff, peripherals and actual save behavior require hardware verification.

## Default behavior

Use Dual-Direct.uf2 or Dual-VPN.uf2 for new installations. The baseline reserves the stock slot and leaves its contents untouched. It does not include the vendor firmware. Maple2WiFi starts on every boot until you log in, enable dual boot in Advanced and save. Upgrading from the older switch-only selector requires a new opt-in. Disabling switching keeps the installed stock image available for later. A combined USB reinstall resets the preference to off. OTA within the same layout preserves the preference records.

## First test

1. Back up the microSD card and any important VMUs first. If possible keep a full private flash backup. Older Maple2WiFi installations may already have used parts of the stock VMU area for OTA. This installer cannot recover previous saves. The smaller offline package cache may need to refill. Avoid using a valuable VMU for the first test.
2. Disconnect the Dreamcast and use BOOTSEL over USB. Copy **Dual-VPN.uf2** for the existing VPN-capable setup or **Dual-Direct.uf2** for Direct. Use only one. The VPN build still needs the existing private VPN configuration. First install requires USB. Existing network profile locations are unchanged.
3. Cold start without the yellow button. Verify Maple2WiFi and its usual configuration. Confirm that holding the button during a cold boot still starts Maple2WiFi. Enable switching using the browser steps below and wait for the restart. Power off.
4. Hold the yellow button before applying power. Release it after about one second. Expect Pico2Maple. Check the OLED and controller, then power cycle without touching GP8. Pico2Maple should return. Use a spare card and a disposable save for VMU tests.
5. Repeat the one-second power-on hold to return to Maple2WiFi. Verify profiles, networking and normal setup gestures. The switch must be released before the selected firmware starts. Holding for five seconds or longer at startup temporarily forces Maple2WiFi without changing the saved selection. For setup or temporary network recovery press again after startup, before the loader contacts the adapter.
6. If stock hangs, remove power, hold GP8 through power-on for six seconds and release. A rejected stock hash falls back to Maple2WiFi. A returned ROM chain call requests USB BOOTSEL. Physical BOOTSEL remains the recovery path. Reinstalling the combined USB image resets selection to Maple2WiFi. Returning to the original single-firmware layout can expose VMU sectors to later OTA writes.

## Implementation

Maple2WiFi starts first in either A/B slot. The selector runs before network, display and core 1 initialization. A stable low at reset followed by release toggles the saved preference. Two alternating 4 KiB records protect against a torn preference write. An ordinary boot does not rewrite either firmware or preference. Trial updates, watchdog reboots and non-normal boots stay in Maple2WiFi. Firmware selection applies to the entire boot. Both firmwares cannot share the Maple port concurrently.

| Physical start | End exclusive | Use |
| --- | --- | --- |
| 000000 | 002000 | RP2350 partition table area |
| 002000 | 0B9000 | Maple2WiFi A, 732 KiB |
| 0B9000 | 1F9000 | Ten stock 128 KiB VMU banks |
| 200000 | 247000 | Resident cache, profiles and service storage |
| 247000 | 280000 | Offline package ring, 228 KiB before overhead |
| 280000 | 337000 | Maple2WiFi B, 732 KiB |
| 338000 | 33A000 | Two preference sectors |
| 340000 | 3F0000 | Pico2Maple, 704 KiB window |
| 3F0000 | 400000 | Reserved for stock settings and Bluetooth |

The optional private bundle extracts only the reviewed RP2350 Arm image from [Pico2Maple-W 2026-11-26](https://github.com/cluoma/Pico2Maple-fw/blob/master/firmware/pico2maple-w_2026-11-26.uf2). The [RP2350 ROM](https://www.raspberrypi.com/documentation/pico-sdk/runtime.html#rom_chain_image) remaps executable flash for the selected image. Two read pointers at offsets 0xA526C and 0xA52AC are redirected to untranslated flash at 0x1C0B9000 and 0x1C3FC000. Erase and program calls already use physical offsets. The input and adjusted payload have fixed SHA-256 checks. Other releases, rotated builds and replacements are rejected. The check detects mismatches and does not establish publisher authenticity. Keep preloaded UF2s private. The builder can omit the vendor image.

## Building and updating

New active-low M2W_SD_CONFIG builds with M2W_OTA default to M2W_DUAL_BOOT enabled. Check older CMake caches explicitly. Only select M2W_DUAL_BOOT=OFF for legacy single-layout targets. Keep M2W_SWITCH_ACTIVE_HIGH off. Use Python 3 with cryptography installed.

```text
python dual_boot.py build/maple_net.uf2 Dual-Direct.uf2
python dual_boot.py build/maple_net.uf2 pico2maple-w_2026-11-26.uf2 Private-Dual.uf2
python tests/test_dual_boot.py build/maple_net.uf2 pico2maple-w_2026-11-26.uf2
cc -std=c11 -Ifirmware tests/test_dual_boot.c -o test_selector
./test_selector
bash tests/test_ota.sh
```

Use the baseline dual UF2 for installation. The second build command is optional for a private preloaded installation. Never copy the raw application to BOOTSEL. The table in ota_service.py is the page generated by picotool partition create from firmware/dual.json. Future OTA requires the updated ota_service.py at both the queue and server ends. Run the server with the usual pairing and OTA directory. Queue the dual image with `python ota_service.py Dual-VPN.uf2` from that directory while Maple2WiFi is running. Only the Maple2WiFi application is sent. A separate authentication context prevents normal SD builds from crossing into this layout. Changing the partition layout still requires USB. The dual builds with the updater can service the stock component from the browser.


## Updating Pico2Maple from the browser

1. Start with a dual installation. To add the updater to an older dual build, install this matching Dual-Direct or Dual-VPN application through the paired Maple2WiFi OTA service, or reinstall the baseline dual image over USB. Never drag the vendor UF2 onto BOOTSEL while keeping dual boot.
2. Back up saves. Boot into Maple2WiFi. Before the loader contacts the adapter, hold GP8 for three seconds. Use a trusted LAN or the temporary setup access point. Open the HTTP address on the OLED, not the Dreamcast address. No SD card is required.
3. Enter the four-digit OLED PIN and choose **Log in**. Open **Advanced** and check **Enable Maple2WiFi and Pico2Maple**. If the approved version is already installed and verified, skip the upload.
4. Otherwise select the official standard Pico2Maple-W 2026-11-26 UF2. Choose **Verify firmware**, then confirm installation. This writes the stock slot immediately. Keep the adapter powered and the loader idle. Finish within the five-minute setup window.
5. Choose **Save and restart** on either page. This commits the opt-in along with the rest of the draft. Cold boot with the yellow button held for one second to switch. To disable switching later, return to Maple2WiFi, clear the checkbox and save.

This is a single stock slot. Losing power, leaving setup or starting the loader mid-write can leave Pico2Maple unavailable. The selector checks the stock digest and falls back to Maple2WiFi. Start setup again and repeat the upload. A lost final response may simply report an already verified image on retry. VMUs, profiles, Bluetooth settings and the Maple2WiFi slots are outside the writable window.

The browser extracts only the RP2350 Arm payload. The Pico checks both relocation preimages and verifies the complete relocated SHA-256 against the same digest used at boot. It retains sector hashes in RAM. On the second pass the Pico checks each sector before writing, skips identical bytes, writes the first sector last and verifies the installed image. No browser-supplied address is used. HTTP is unencrypted, so avoid shared networks.

New releases need layout and storage review before use. Update the builder, OTA parser, selector and upload checks together. Distribute the compatible Maple2WiFi update first. This version rejects unreviewed releases, rotated builds and combined installers.
