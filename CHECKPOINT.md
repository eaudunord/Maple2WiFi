# OpenMenu checkpoint · Packages 03 / WinCE

This proof of concept uses a Pico2Maple with a **Pico 2 W**, a GDEMU and a supported game image. The loader identifies the mounted disc, verifies the selected package and applies it in RAM. Resetting clears the game edits. No separate loader slot or adjacent game is required.

## First installation

1. Back up your GDEMU card, VMUs and any existing adapter settings. Review the [flash layout and recovery notes](DUAL-BOOT.md). Disconnect the adapter from the Dreamcast. Hold BOOTSEL while connecting it to the PC and copy [Dual-Direct.uf2](firmware/templates/Dual-Direct.uf2) to the boot drive. Wait for it to restart, then disconnect USB. This is a ready-to-flash installer. The two standalone templates use a different setup.
2. Put the adapter in port D. Before starting the loader, follow the OLED prompts or hold the yellow button for three seconds. Join the temporary network if prompted. Open the displayed address and log in with the four-digit PIN. Configure LAN and Dreamcast settings, then save and restart. Use the Dreamcast address for game port forwards and the Pico management address for the debug server. [Network profiles and setup](SD-CONFIG.md)
3. Choose one delivery method below. The Pico microSD and GDEMU card have different jobs. Do not put your pairing key on either card as a loose file.
4. Build the [companion Card Manager](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle/blob/main/MAPLE2WIFI.md). Choose openMenu, enable Maple2WiFi and regenerate the menu. Keep your original game folders. The loader should display **Packages 03 / WinCE**.
5. Highlight a game, press **X** in Folders or **B** in other views and choose **Launch with Maple2WiFi**. Verify the package label before pressing **A**. **B** starts normally. If no package matches, check the game revision and the selected delivery method. A translated or repacked image can have a different identity even with the same product code.

## Delivery from the Pico microSD

Use the [bundle index](patches/packages/README.md). Copy a download to the FAT32 card in the adapter under `M2W/` using its SD filename, for example `M2W/759AEE7C.M2W` for StarLancer. Power down before inserting or removing the card. You can install multiple titles together. No PC is needed during play. Use trusted bundles only.

## Delivery from a LAN PC

From the Maple2WiFi repository root, use Python 3.10 or newer. Run the first command once for a new server. It creates the legacy base catalog, a random 32-byte key and a private copy of the public bundles. Existing installations should keep their key and copy desired updates to `paired-patches/packages/` instead. Keep one package per source identity.

```sh
python setup_server.py
python -m pip install cryptography
python setup_pico.py --pair paired-patches/patch.key --patch-host 192.0.2.20 --debug-host 192.0.2.20
python debug_server.py --bind 192.0.2.20 --pico 192.0.2.45 --patches paired-patches
```

Replace the example addresses with the PC and Pico management IPv4 addresses. For cardless pairing, join the adapter setup network for the third command, then reconnect to your LAN before starting the server. This provisioning step replaces service settings and disables omitted features. For card-based pairing use [setup_sd.py](setup_sd.py) with the same key as described in [SD configuration](SD-CONFIG.md). Allow UDP 47980 from the Pico on your LAN. Keep logs, pairing keys, profiles and configured images private. A network package can take priority over an SD copy. The displayed whitelist revision is independent of the package list.

## What to test

- **Unreal Tournament US** uses Broadband with RGB support. **PSO Ver. 2** targets stock PAL gameplay over the virtual BBA. Ship and lobby navigation improved in hardware testing. No US or JP PSO package is included.
- **ChuChu Rocket US** has hardware evidence for gameplay, browser return and DTR disconnect. **Daytona USA** needs a browser-return retest. **Power Smash JP** reached its game server on a VPN build. Direct alone does not supply the required VPN. [VPN source and prerequisites](VPN.md)
- **Sega Rally 2 JP** reached its server on hardware. The other six WinCE games use a later boot check. StarLancer reached patched WinCE in Flycast after the loader fix and still needs a console retest. [WinCE matrix](game/runtime/WINCE.md)
- Other packages are experimental. These observations cover specific builds and do not establish every slot, browser, region or server combination. [Reload and hardware checks](game/runtime/RELOAD.md)

Only Dual-Direct is included for this workflow. Vendor firmware, VPN client dependencies, operator profiles and game images are separate. For developer work see [bundle formats](game/runtime/PACKAGES.md), [hook authoring](game/runtime/AUTHORING.md) and [build notes](BUILD.md). The GUI exporter handles same-size initial executable edits within 32 KiB. Large translations with external assets, such as Culdcept II English, need a pre-translated image and a matching networking package. No Culdcept II package is included.
