# Credits

**Maple2WiFi project credit · ChatGPT 6.3 Astra**

The project owner directed development and tested games on original hardware. ChatGPT 6.3 Astra generated most of the code and documentation.

## Hardware, software and design references

- [Pico2Maple](https://github.com/cluoma/Pico2Maple-fw) by cluoma documents compatible hardware wiring. Maple2WiFi is an independent firmware implementation.
- [BlueRetro](https://github.com/darthcloud/BlueRetro) by Jacques Gagnon provided a reference for Maple framing and timing.
- Marcus Comstedt's [Maple bus](https://mc.pp.se/dc/maplebus.html) and [wire protocol](https://mc.pp.se/dc/maplewire.html) notes describe the Dreamcast hardware.
- [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk), [lwIP](https://github.com/lwip-tcpip/lwip) and the SDK's CYW43 driver provide the platform and networking libraries.
- [DreamSDK](https://www.dreamsdk.org/) provides a compatible SH-4 toolchain.
- [KallistiOS](https://github.com/KallistiOS/KallistiOS) provides the Dreamcast loader runtime and boot utilities.
- The game loader uses Rajdhani SemiBold by Indian Type Foundry under the [SIL Open Font License](game/shared/Rajdhani-OFL.txt) and the Odibee Sans wordmark.
- The settings page uses a subset of Odibee Sans. The [SIL Open Font License and copyright notice](OdibeeSans-OFL.txt) accompany the firmware.
- The DCNet implementation uses the [DreamPi DCNet client](https://github.com/scrivanidc/dreampi_custom_scripts/tree/main/DCNET_V2) and [Flycast transport](https://github.com/flyinghead/flycast/blob/master/core/network/dcnet.cpp) as protocol references.
- [DC-PicoLink](https://github.com/blaskkaffe/DC-PicoLink/tree/1977271) by blaskkaffe and contributors supplies the [VPN client and packet filters](firmware/vendor/dc-picolink/LICENSE). The client uses the configured CA, TLS authentication and server certificate purpose. It does not check certificate dates or match a server hostname. Use only profiles from a trusted game network.
- [Dreamcast Live](https://dreamcastlive.net/connection-guide/) documents community DNS settings for US Quake III.

This is an unofficial experiment. Third-party projects and game assets remain subject to their respective licenses and rights. No proprietary game executable, BIOS, SDK checkout or original adapter firmware is distributed here.

The web setup page uses a subset of [Odibee Sans](OdibeeSans-OFL.txt) under the SIL Open Font License.

## Licenses for software included in the firmware

Keep the following notices with the Maple2WiFi installer and derived firmware. The CYW43 driver uses the Raspberry Pi device license.

- [Pico SDK](firmware/notices/pico-sdk.txt) and [printf](firmware/notices/printf.txt)
- [CYW43 driver](firmware/notices/cyw43.txt) and [lwIP](firmware/notices/lwip.txt)
- [Newlib](firmware/notices/newlib.txt) and [TinyUSB](firmware/notices/tinyusb.txt)
- [FatFs](firmware/notices/fatfs.txt) and [Mbed TLS](firmware/notices/mbedtls.txt)
