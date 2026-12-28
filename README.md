# Maple2WiFi

Connect a Dreamcast to the network through a Pico 2 W on Maple port D. Choose the setup that matches your hardware.

| Setup | What to use |
| --- | --- |
| GDEMU and openMenu | [Start here](CHECKPOINT.md) with the [Dual-Direct installer](firmware/templates/Dual-Direct.uf2), [16 game bundles](patches/packages/README.md) and [companion menu](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle). The original disc image stays unchanged. |
| Standalone Quake III Arena or Alien Front Online | [Apply a DCP and configure a template](#standalone-quick-start). This route supports direct Wi-Fi or a DreamPi serial bridge. |

The openMenu build supports browser configuration, optional USB Ethernet, separate management and game addresses, local patch delivery and paired firmware updates. See the [hardware checklist](Hardware-QA.html) and [roadmap](ROADMAP.md).

## Project status — Proof of concept

Maple2WiFi demonstrates how the Dreamcast Maple bus can provide a network connection for existing commercial games. With a Pico 2 W on controller port D, the US release of Quake III Arena has successfully joined online game servers on original Dreamcast hardware in both Direct Wi-Fi and DreamPi bridge modes.

**ChatGPT 6.3 Astra** generated nearly all of the code. The project owner directed development, tested both modes on hardware and verified online play.

The goal is for the Dreamcast community to take this work further. Fork the project, improve the firmware, port it to other adapters or add support for another game. Contributions, independent implementations and commercial integrations are welcome. The [Maple protocol and porting notes](PROTOCOL.md) are a good place to start.

**Expansion slot compatibility** is a release requirement for all Maple2WiFi networking patches. Test gameplay, browser and return paths through the Pico with the modem, broadband adapter, LAN adapter and an empty slot. See the [slot checks and hardware gate](game/runtime/RELOAD.md#expansion-slot-requirement) for coverage and limitations.

**Firmware test status** — The standalone templates include session recovery changes tested on the host. Hardware confirmation applies to the original builds. Keep your last working private UF2 for rollback. The Quake III patch is unchanged. Alien Front Online v1.000 US reached the lobby on hardware. Gameplay with general TCP forwarding still needs a console retest.

The [AFO-specific resident loader](game/resident/README.md) reached an online match on hardware with a stock disc image. The experimental [shared Katana hook](game/shared/README.md) uses one relocatable driver across AFO and both T13306M discs. The shared build has only been tested offline.

## Standalone DCP networking modes

Each [standalone DCP](patches/README.md) works with either mode. Switch modes by changing the Pico firmware.

| Mode | Where PPP ends | What you need |
| --- | --- | --- |
| [Direct Wi-Fi](DIRECT.md) | Pico 2 W | Outbound IPv4 TCP and UDP over Wi-Fi. Start here for Quake III. |
| [DreamPi bridge](DREAMPI.md) | DreamPi | A Linux host running the bridge, a Hayes responder and pppd. |

Select **Internet Game** in Quake III or **Online** in Alien Front Online. Both use dial-up settings and keep the original modem commands and PPP stack. This prototype does not enable Quake III's broadband adapter menu.

## Hardware

- Dreamcast, controller in A, dedicated Pico 2 W adapter in D.
- [Pico2Maple wiring reference](https://github.com/cluoma/Pico2Maple-fw) with Maple lines on GP16 and GP17. Grounding GP15 selects GP6 and GP7. Both layouts assume the standard onboard Pico 2 W radio.
- A 2.4 GHz Wi-Fi network with WPA2 personal authentication.

This standalone firmware replaces the adapter's controller, VMU and Bluetooth functions while installed. Save your original firmware for rollback. Additional games, USB4Maple and BlueRetro hardware would require separate ports.

## Standalone quick start

1. Download the repository ZIP from **Code → Download ZIP** and extract it if you haven't already. Keep the folders together. Both blank Pico 2 W templates are included.
2. [Choose the matching DCP](patches/README.md) and apply it to a clean US disc image using Universal Dreamcast Patcher. The game needs no compiler or command-line tools. If you already use the working Maple image, keep it.
3. Install [Python 3](https://www.python.org/downloads/) if needed. Open a terminal in the folder containing [configure.py](configure.py). Run one command.

   | Windows PowerShell | macOS or Linux |
   | --- | --- |
   | `py configure.py` | `python3 configure.py` |

4. Press **Enter** for Direct Wi-Fi or type **2** for DreamPi. For Direct Wi-Fi, [choose a network option](DIRECT.md#lan-setup). Use **1** for a static address with manual forwarding or DMZ, **2** for DHCP with experimental UPnP, or **3** (default) for plain DHCP. Enter the Wi-Fi name and WPA2 passphrase. The password stays hidden. Bridge mode also asks for the DreamPi's LAN IPv4 address. The script works offline and creates `dist` automatically. Running it again replaces the private file for that mode.
5. Disconnect the adapter from the Dreamcast. Hold **BOOTSEL** while connecting USB to the computer. Release it when the boot drive appears. Copy only the **PRIVATE** file printed by the script to the drive.

   | Mode | Generated file to flash |
   | --- | --- |
   | Direct Wi-Fi | `dist/PRIVATE-QuakeIII-Direct.uf2` |
   | DreamPi bridge | `dist/PRIVATE-Pico2W.uf2` |

6. Wait for the drive to disappear, disconnect USB and plug the adapter into port D. Follow [Direct Wi-Fi](DIRECT.md) or [DreamPi bridge](DREAMPI.md) to connect.

Read the Wi-Fi MAC on the bottom line of the Pico display when no game is connected.

No SDK, compiler or Python packages are needed for setup. The [direct template](firmware/templates/QuakeIII-Direct-template.uf2) and [bridge template](firmware/templates/maple_net-template.uf2) have empty settings. Flash only the generated file. If a template check fails, extract a fresh copy of the entire ZIP.

When using DHCP the Pico advertises `maple2wifi` over DHCP. [Alien Front Online](game/ALIEN_FRONT.md) needs UDP 7980 forwarded to the correct LAN address for the selected mode.

## Standalone OLED status

Both firmware modes automatically detect the optional 128×64 SSD1306 on GP4 (SDA) and GP5 (SCL), at I²C address 0x3C or 0x3D. No setup is needed. A missing screen leaves networking enabled. A display write failure disables further screen updates until reboot.

The top line shows `maple2wifi` and the mode. The large address is always the Pico's Wi-Fi IPv4 address. In bridge mode the smaller **PI** line identifies the DreamPi. The display never shows the Wi-Fi password or SSID.

| Message | What it means |
| --- | --- |
| SETUP NEEDED | Run the configuration script and flash the private UF2. |
| WI-FI AUTH FAILED / NETWORK NOT FOUND | Check the passphrase, network name and 2.4 GHz coverage. |
| CHECKING STATIC IP / STATIC IP READY | The Pico probes the address before using it. |
| IP CONFLICT | Another device answered. The Pico retries after 30 seconds. |
| UPNP 7980 OK / PORT ALREADY SET | The router reported a new or existing mapping to the Pico. |
| PORT CONFLICT 7980 / MANUAL UDP 7980 | Check the router rule and the Pico address. See [LAN setup](DIRECT.md#lan-setup). |
| WAITING FOR DHCP | The Pico has associated and needs a LAN address. |
| WAITING FOR GAME | Wi-Fi is ready. Start the patched game's online mode. |
| NEGOTIATING PPP / PPP CONNECTED | The direct adapter is negotiating or has established the console link. Game login is a separate step. |
| AFO TCP / AFO REPLY | UDP 7980 is bound. REPLY means the adapter saw a translated TCP reply without a reset. Check inbound gameplay separately. |
| DREAMPI CONNECTED | The TCP connection to the Pi is up. The Pi handles PPP. |
| NO CARRIER / DREAMPI LOST | Check the link, hang up and dial again. |

TX and RX count serial bytes processed from the game and queued toward it during the session, including modem and PPP framing. B, K and M indicate bytes, KiB and MiB.

## Sharing safely

Each [included DCP](patches/README.md) contains one xdelta patch. Older full-file DCPs contain the game executable and must stay private. Personalized firmware contains the SSID and passphrase in plaintext. Keep private UF2 files, disc images and local build reports out of shared archives. To share only version-controlled files, use a Git archive from a reviewed commit.

```sh
git archive --format=zip --prefix=Maple2WiFi/ -o Maple2WiFi-source.zip HEAD
```

## License

Maple2WiFi's original code and documentation are available under the [MIT License](LICENSE). Third-party components retain their own licenses. See [credits and firmware notices](CREDITS.md) for details.

## Further reading

- [Potential roadmap and native game API](ROADMAP.md)
- [Build prerequisites, tests and validation](BUILD.md)
- [Maple protocol and porting notes](PROTOCOL.md)
- [Credits and upstream references](CREDITS.md)
