# Developer guide

For normal use, follow the [installation guide](README.md). You can install [Maple2WiFi.uf2](firmware/Maple2WiFi.uf2) without compiling anything.

## Build the adapter firmware

Use Linux or WSL with CMake, an Arm embedded GCC toolchain, Python 3.10 or newer, and [Pico SDK 2.3.1](https://github.com/raspberrypi/pico-sdk/tree/2.3.1) with its submodules. Set `PICO_SDK_PATH` to the SDK directory. The SDK may fetch picotool on the first build.

From the repository root, run the following commands.

```sh
python3 -m pip install cryptography
bash firmware/build.sh
```

The installer is `dist/Maple2WiFi.uf2`. The intermediate application in `build/` lacks the installer layout. Use the installer for USB or wireless updates. No Wi-Fi settings, pairing key, vendor firmware or VPN credentials are required to build it. The VPN client source and license are in [firmware/vendor/dc-picolink](firmware/vendor/dc-picolink).

## Build the Dreamcast loader

The [companion project](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle/blob/main/MAPLE2WIFI.md) includes a compiled loader and instructions for building Card Manager. To work on the loader itself, use a Dreamcast KallistiOS toolchain with the openMenu GD-ROM filesystem changes, SH-4 GCC and Python 3. Set `KOS_TOOLCHAIN` to your CMake toolchain file. Ensure the SH-4 tools are on PATH.

```sh
cmake -S game/shared -B build/shared -DCMAKE_TOOLCHAIN_FILE="$KOS_TOOLCHAIN"
cmake --build build/shared
```

Copy `build/shared/M2W.BIN` to Card Manager's `tools/openMenu` directory and regenerate the GDEMU menu. The default build gets game packages from the adapter. The optional `M2W_DIAGNOSTIC_DIR` setting embeds local test residents and requires separate builds of the relevant games. It is unnecessary for the downloadable packages.

Keep the loader metadata in `game/shared/catalog`, adapter frames in `firmware/catalog` and `whitelist.json` together. Adding a package for an existing loader feature does not require regenerating these files.

## Game development

- [How packages work](game/runtime/PACKAGES.md)
- [Authoring patches](game/runtime/AUTHORING.md) and [handling executable reloads](game/runtime/RELOAD.md)
- [Windows CE games](game/runtime/WINCE.md) and [Phantasy Star Online](game/runtime/pso/README.md)
- [Compatibility scanner](tools/COMPATIBILITY.md) and [library detection](tools/LIBRARIES.md)
- [Maple protocol](PROTOCOL.md) and [roadmap](ROADMAP.md)

## Run tests

Run these commands from the repository root with GCC installed. The server test needs UDP port 47980 available on loopback. Some tests use a local game image, survey data or the SH-4 compiler and skip when those inputs are absent.

```sh
python3 -B -m unittest discover -s tests
bash tests/test_display.sh
bash tests/test_direct.sh
bash tests/test_ota.sh
bash tests/test_vpn.sh
```

The VPN test needs OpenSSL, OpenVPN 2.6 or later, iproute2, TUN and Linux user and network namespaces. It uses temporary profiles and an isolated local server. It runs the same executable with no profiles and with an active tunnel.

Before sharing a new game patch, check login, gameplay, disconnect, redial and browser return where applicable. Test with an empty expansion slot, a modem, a broadband adapter and a LAN adapter. Keep disc images, profiles, keys and logs out of Git.
