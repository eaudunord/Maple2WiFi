# Build Maple2WiFi

You can [install the ready-made firmware](README.md) without building anything. If you're changing the code, start with the part you're working on.

| I want to... | Where to start |
|---|---|
| Add networking to a Dreamcast game | [Native SDK](sdk/README.md) |
| Change the web setup pages or how the adapter connects | [Adapter firmware](#build-the-adapter-firmware) |
| Change what appears on the TV | [Dreamcast loader](#build-the-dreamcast-loader) |
| Send a program from my PC to the console | [Standalone dcload-ip disc](game/dcload/README.md) |

## Build the native SDK

In a KOS shell, run `make -C sdk SERVER=192.168.0.21` with your PC address. See the [developer guide](sdk/README.md) for socket integration, example binaries and offline tests.

## Build the adapter firmware

Use Linux or WSL with CMake, an Arm embedded GCC toolchain, Python 3.10 or newer, and [Pico SDK 2.3.1](https://github.com/raspberrypi/pico-sdk/tree/2.3.1) with its submodules. Set `PICO_SDK_PATH` to the SDK directory. The SDK may fetch picotool on the first build.

From the repository root, run the following commands.

```sh
python3 -m pip install cryptography
M2W_VERSION=0.9.0-beta.2 M2W_MIN_LOADER=5 bash firmware/build.sh
```

Use `dist/Maple2WiFi.uf2` for USB or wireless updates. The file in `build/` is only part of the installer. No Wi-Fi settings, pairing key, vendor firmware or VPN credentials are required to build it. The VPN client source and license are in [firmware/vendor/dc-picolink](firmware/vendor/dc-picolink).

## Assemble a player release

The standard firmware build contains no VPN profiles. For a release that includes profiles approved by the network operator, build in a private directory outside Git. Set `M2W_PROFILE_HEADER` to the absolute path of the operator header before running the firmware build command above. It supplies a `vpn_profiles` array of complete client profiles. Anyone with the UF2 can recover those profiles. Never include a personal account, setup backup or publisher signing key.

This build also uses the host C compiler and Python to compress the setup pages. Check the firmware against the 644 KiB application limit, verify the profiles and test the adapter on hardware. Saved profiles take priority over the ones in the firmware. Include the approved set in each firmware update if players need continued access.

Place the checked installer in `dist/current/Maple2WiFi-Release.uf2` beside the checkout. The packaging script expects the Windows Card Manager folder, the matching SD patch collection and the verified boot files in `build/loader5-beta`. Review the installer hash in `tools/package_release.py` for each build. With `markdown-it-py`, `cryptography` and `lz4` installed, run `python tools/package_release.py` from the project directory. It checks the files and creates `Maple2WiFi-Release.zip` and a standalone `README.html` in `dist/current`. Keep the generated ZIP and installer outside the source tree.

## Build the Dreamcast loader

The local UI build uses Pillow, fonttools and brotli in the build Python environment. The script reads Odibee Sans from firmware/setup_ui.h and rasterizes the included Rajdhani SemiBold at build time. Set M2W_UI_FONT to an appropriate local TrueType font path to override the default. Regenerate glyphs.h and the game bootstrap after a font change. Check font redistribution rights before distributing a new build.

For the game disc and openMenu, build STAGE2.BIN below and follow the [dcload packaging steps](game/dcload/README.md#rebuild). Use release 5 for both steps. Set `-DM2W_STAGE_RELEASE=5` explicitly if reusing a CMake directory. The two launch modes share that stage. The CMake bootstrap target is the earlier KOS bootstrap.

The [companion project](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle/blob/main/MAPLE2WIFI.md) includes a compiled loader and instructions for building Card Manager. To work on the loader itself, use a Dreamcast KallistiOS toolchain with the openMenu GD-ROM filesystem changes, SH-4 GCC and Python 3. Set `KOS_TOOLCHAIN` to your CMake toolchain file. Ensure the SH-4 tools are on PATH.

```sh
cmake -S game/shared -B build/shared -DCMAKE_TOOLCHAIN_FILE="$KOS_TOOLCHAIN"
cmake --build build/shared --target STAGE2.BIN
```

See [Loader updates](LOADER.md) for the two-stage boot process and signing instructions. Use the complete bootstrap for both launch paths.

Copy `build/dclan/menu/M2W.BIN` to Card Manager's `tools/openMenu` directory and regenerate the GDEMU menu. The default build gets game packages from the adapter. The optional `M2W_DIAGNOSTIC_DIR` setting embeds local test residents and requires separate builds of the relevant games. It is unnecessary for the downloadable packages.

Keep the loader metadata in `game/shared/catalog`, adapter frames in `firmware/catalog` and `whitelist.json` together. Adding a package for an existing loader feature does not require regenerating these files.

### Experimental retail disc loader

The dcload packaging step creates both menu and retail images. The retail variant waits for a physical disc swap. The commands below require the KOS utilities `scramble` and `makeip`, plus `mkisofs` and `cdi4dc`.

```sh
cd build/dclan/retail
mkdir -p cdroot
scramble M2W.BIN cdroot/1ST_READ.BIN
makeip -g M2W_RETAIL01 IP.BIN
mkisofs -C 0,11702 -V M2W_RETAIL01 -G IP.BIN -J -r -l -o boot.iso cdroot
cdi4dc boot.iso Maple2WiFi-Retail01.cdi
cd ../..
```

Burn the CDI as a disc image. Boot it with the controller in A and the adapter in D. Wait for the prompt and for the drive to stop. Insert a matching original GD-ROM, close the lid and press **A**. Verify the title before running the patch. Use the same SD card or server as openMenu. The prompt has been seen in Flycast. Physical disc swapping and game launch still need hardware verification.

## Game development

The [downloadable packages](patches/packages/README.md) and the trial builders have separate release histories. Six packaged drivers retain their previous compiled layouts with the diagnostic border writes disabled in place. These are Culdcept II, Quake III Arena, Unreal Tournament and the three PSO Ver. 2 regions. A fresh build can differ in size and hash. Use the symbols from the exact build under test.

- [How packages work](game/runtime/PACKAGES.md)
- [Community patch sources and offline manifest builder](PATCH-SOURCES.md)
- [Authoring patches](game/runtime/AUTHORING.md) and [handling executable reloads](game/runtime/RELOAD.md)
- [Windows CE games](game/runtime/WINCE.md) and [Phantasy Star Online](game/runtime/pso/README.md)
- [Compatibility scanner](tools/COMPATIBILITY.md) and [library detection](tools/LIBRARIES.md)
- [Maple protocol](PROTOCOL.md) and [roadmap](ROADMAP.md)

## Run tests

Run these commands from the repository root on Linux or WSL with the firmware build dependencies, host GCC and its address and undefined behavior sanitizers. The server test asks the OS for an available loopback port. Some tests need a local game image, survey data or the SH-4 compiler and skip when those inputs are absent.

```sh
python3 -B -m unittest discover -s tests
bash tests/test_display.sh
bash tests/test_direct.sh
bash tests/test_ota.sh
bash tests/test_vpn.sh
```

The VPN test needs OpenSSL, OpenVPN 2.6 or later, iproute2, TUN and Linux user and network namespaces. It uses temporary profiles and an isolated local server. It runs the same executable with no profiles and with an active tunnel.

Use `M2W_TEST_GDI` to supply a local game for the reload tests. For the separate manifest and preimage test, follow [Library patch strategies](tools/LIBRARIES.md). With Node.js and a local copy of the [supported vendor firmware](DUAL-BOOT.md), run `node tests/test_stock_page.js path/to/vendor.uf2` to exercise the browser updater.

## Before a release

1. Build from a clean copy of the intended files. Compare the installer with `firmware/Maple2WiFi.uf2`. The SDK embeds a build date. Investigate other differences. Never substitute a provisioned flash dump or the intermediate application.
2. Keep one package per disc identity. Update the [game table](patches/packages/README.md) and regenerate the checksums from the package directory with `sha256sum *.m2w > SHA256SUMS`. Run the unit suite again to check a fresh server install, the SD filenames and the package set.
3. Run the [Maple timing audit](tools/maple_audit/README.md) on the exact files. Keep local disc paths, generated reports and emulator captures outside the repository. Label host, emulator and hardware results separately.

Before sharing a new game patch, check login, gameplay, disconnect, redial and browser return where applicable. Test with an empty expansion slot, a modem, a broadband adapter and a LAN adapter. Keep disc images, profiles, keys and logs out of Git.
