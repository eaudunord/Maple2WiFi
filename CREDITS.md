# Credits

**Maple2WiFi project credit · ChatGPT 6.3 Astra**

The project includes the Quake III SH-4 transport, the Pico 2 W Maple implementation, both networking modes, the Linux PTY bridge, build tools, tests and documentation. The project owner supplied the hardware, game media and reference material, and confirmed both modes on a real Dreamcast.

## References and dependencies

- [Pico2Maple](https://github.com/cluoma/Pico2Maple-fw) by cluoma documents compatible hardware wiring. Maple2WiFi is an independent firmware implementation.
- [BlueRetro](https://github.com/darthcloud/BlueRetro) by Jacques Gagnon provided a reference for Maple framing and timing.
- Marcus Comstedt's [Maple bus](https://mc.pp.se/dc/maplebus.html) and [wire protocol](https://mc.pp.se/dc/maplewire.html) notes describe the Dreamcast hardware.
- [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk), [lwIP](https://github.com/lwip-tcpip/lwip) and the SDK's CYW43 driver provide the platform and networking libraries.
- [DreamSDK](https://www.dreamsdk.org/) provides a compatible SH-4 toolchain. EDCRE by Alex Free regenerates Mode 1 sector checksums for the optional GDI build.
- [Universal Dreamcast Patcher](https://github.com/DerekPascarella/UniversalDreamcastPatcher) by Derek Pascarella applies the included DCP. [xdelta3](https://github.com/jmacd/xdelta) by Joshua MacDonald generates the binary delta.
- [Dreamcast Live](https://dreamcastlive.net/connection-guide/) documents community DNS settings for US Quake III.

This is an unofficial experiment. Third-party projects and game assets remain subject to their respective licenses and rights. No proprietary game executable, BIOS, SDK checkout or original adapter firmware is distributed here.

## Bundled firmware notices

Keep the following notices with the Pico 2 W templates and derived firmware. The CYW43 driver uses the Raspberry Pi device license.

- [Pico SDK](firmware/notices/pico-sdk.txt) and [printf](firmware/notices/printf.txt)
- [CYW43 driver](firmware/notices/cyw43.txt) and [lwIP](firmware/notices/lwip.txt)
- [Newlib](firmware/notices/newlib.txt) and [TinyUSB](firmware/notices/tinyusb.txt)
- [FatFs](firmware/notices/fatfs.txt) and [Mbed TLS](firmware/notices/mbedtls.txt) for Dual-Direct
