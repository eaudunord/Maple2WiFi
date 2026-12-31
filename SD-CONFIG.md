# Network settings

[First-time setup](README.md) Â· [VPN](VPN.md) Â· [Patch server](SERVER.md)

## Change your Wi-Fi network

While disconnected from online play, hold the front button for **three seconds** and release it. On a phone or computer connected to the same network, open the address on the adapter screen. Enter the four-digit PIN and select **Log in**.

Select a network profile. Pick an empty one to keep your current network. Choose **Search for networks**, select a network, choose **Next**, enter its password and choose **Finish**. You can store up to four networks. The selected one is used at startup.

![The first profile is in use. Select a different profile to keep this one.](docs/images/wifi.png)

If you can't reach the old network, hold the front button for **ten seconds**. This temporarily starts first-time setup and keeps your saved networks. If Ethernet is connected, unplug it first to use the temporary Wi-Fi network.

**Save and restart** saves changes from both pages. **Exit without saving** discards them. Tap the front button to close setup without saving. Setup also closes after five minutes or when the loader or a network session starts. You can reopen it after disconnecting.

The screen shows the game title, connection type and upload and download speeds in kilobits per second. Open setup to see the Pico address and PIN. Dreamcast Settings lists the Dreamcast LAN address, the MAC address shared with the Pico on the LAN and the virtual broadband adapter MAC.

## DCNet for modem and broadband games

Switch modes **before launching the game**.

1. While offline, double-tap the front button. Look for **Use DCNet?** or **Use normal routing?**
2. Within five seconds, press the button again and hold it for the three-second countdown. Release early to cancel.
3. Wait for **Ready**. The adapter tries each region three times to find the quickest server. If you launch early, it uses the best reply so far or the default server.

Choose DHCP and automatic DNS in broadband games where available. DCNet handles the game's network, including address assignment and DNS. The Pico skips local game redirects, port forwarding, VPN routing and DCNow reporting for this session. DCNet receives your game traffic over an unencrypted connection. Use dedicated game credentials.

To switch back, disconnect, repeat the gesture or restart the adapter, then relaunch from openMenu. Relaunching matters for Hundred Swords and Rune Jade. For recognized packages that include a server redirect, the Pico omits that redirect when loading for DCNet. Your saved package stays unchanged. Other versions may still include a redirect.

### Checking a connection

The debug log shows the selected region and the TCP port under `DCNET_CONNECTED`. A successful tunnel connection does not guarantee that the service hosts the game.

**Outtrigger US v1.003** can take more than ten seconds to obtain an address. The current [game patch](patches/packages/README.md) allows up to six DHCP discovery attempts when the Pico confirms DCNet. Normal routing keeps three attempts. The game continues as soon as the server replies. If it still times out, check the [DHCP log](SERVER.md#dcnet-broadband-diagnostics) and update both the patch and firmware.

| Game connection | TCP port |
| --- | --- |
| Standard modem | 7654 |
| Virtual On, Power Smash and Pro Yakyuu Net (recognized discs) | 7656 |
| Broadband Ethernet | 7655 |

With no confirmed package identity, a dial string containing `5360010` selects 7656. Discovery uses UDP 7655. See the [DreamPi DCNet client](https://github.com/scrivanidc/dreampi_custom_scripts/tree/main/DCNET_V2) and [Flycast network protocol](https://github.com/flyinghead/flycast/blob/master/core/network/dcnet.cpp).

## Ethernet

Connect a supported USB Ethernet adapter to the Pico2Maple before powering on. Wired networking takes priority. The screen shows the setup address once the router assigns one. Leave the Wi-Fi name blank for a wired-only profile.

The driver recognizes ASIX AX88772 variants and AX88179. The USB identifiers are `0B95:7720`, `0B95:772A`, `0B95:772B` and `0B95:1790`. Manufacturers sometimes change chips without changing the product name.

## Which address do I use?

| Task | Address |
|---|---|
| Open settings, receive logs or serve patches | The adapter address shown on the screen |
| Forward a port for a game | The Dreamcast address under **Dreamcast Settings**, usually ending in .98 |

![Dreamcast Settings shows the address to use for game ports, here 192.168.1.98](docs/images/address.png)

Start with **DHCP**. Your router gives the adapter an address automatically. Keep the Dreamcast address free for games. If another device already uses it, choose a free address under **Static IP / manual port forwarding**. Keep it outside the range your router assigns automatically. Saving tests the address and router connection.

### Trouble connecting to a lobby?

Under **Advanced > Game compatibility**, leave **GameSpy connection fix** enabled unless you are troubleshooting. Some routers reject the way older games open a connection. The fix removes the extra push flag from those requests for modem and broadband games. It applies to the selected network profile.

### Hosting a game

Select **DHCP + UPnP** if you want the adapter to request temporary forwards for the game you launch. The router must allow the adapter to request ports for the Dreamcast address. If you see a conflict or your router refuses, check its existing rules. For manual forwarding, use the **Dreamcast address**. Keep the adapter's settings and patch server private.

| Game | Ports requested |
| --- | --- |
| Alien Front Online | UDP 7980 when the lobby connects |
| ChuChu Rocket! | UDP 9789 |
| The Next Tetris | TCP and UDP 3512 |
| Ooga Booga | UDP 6001 |
| StarLancer | UDP 6500, TCP 47624, active DirectPlay ports |
| World Series Baseball 2K2 | UDP 13713 and 37171 |
| Worms World Party | TCP 17219 |

The adapter checks each mapping first. It leaves existing rules in place and stops renewing its own ten-minute leases when the session ends. For DirectPlay it adds individual TCP or UDP ports from 2300 through 2400 as the game sends from them, up to 16 total mappings per session. A port used only for incoming traffic may still need a manual rule.

Daytona USA asks OpenDNS for the public address of your connection when a session starts. It uses the answer to identify your Dreamcast in race invitations. This works independently of the UPnP setting. If the lookup fails, the adapter can still correct the other player's address.

Games using the broadband adapter normally keep their own static address or DNS settings. Choose **Force adapter configuration** if you want them to use the adapter's settings instead.

## Where settings are saved

Swapping cards won't change your network. The Pico keeps your settings in its own memory.

- **Back up to SD card** saves a copy of your last saved settings to `M2W/SETTINGS.BIN`. Save and restart first if you've made changes.
- **Restore from SD card** loads that backup on the same Pico. Another Pico can't read it.
![Backup and restore with a card inserted and no backup available yet](docs/images/backups.png)

Power off before changing cards. See [how to test a backup](SETTINGS-TEST.md#other-hardware-checks).

Use setup only on a trusted network. The browser connection uses HTTP. Keep the card, backups and logs private. Dreamcast Now sharing is optional. Leave it off if you don't want to send presence information.

## Dreamcast Now

Enable sharing under **Advanced > Dreamcast Now**. Your name, game and online status may be public. Leave the name blank to skip profile setup. The adapter only sets a name on an unnamed profile. The Gravatar email is optional. Presence updates wait for a quiet period in game traffic, so your status may take a while to appear.

With sharing enabled, the Pico starts synchronizing its clock when the network comes up. Sharing starts after game traffic and stays off during DCNet sessions. See [Dreamcast Now diagnostics](SERVER.md#dreamcast-now-diagnostics) for the events to check.

## Where the adapter looks for patches

Open **Advanced > Patch sources and updates**. The Pico checks priority 1 first and stops at the first usable patch. In this example it tries GitHub before the SD card.

![GitHub at priority 1 and the SD card at priority 2](docs/images/sources.png)

To try your own copy first, give **SD card** priority 1. The Pico looks in `/M2W/`. If the card or file is missing or the patch header is invalid, it tries the next source. The default order puts the card last by default.

Clear **Enable** to skip card patches even when offline. You can still use the card for backups, logs and manual loader installs. Firmware checks only use online sources. Choose **Save and restart** when you're done.
