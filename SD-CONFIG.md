# Network settings

[First-time setup](README.md) · [VPN](VPN.md) · [Patch server](SERVER.md)

## Change your Wi-Fi network

Before launching a game, hold the yellow button for **three seconds** and release it. On a phone or computer connected to the same network, open the address on the adapter screen. Enter the four-digit PIN and select **Log in**.

Under **LAN Settings**, choose a network slot. Pick an empty one to keep your current network. Enter the new Wi-Fi name and password and choose **Save and restart**. You can store up to four networks. The selected one is used at startup.

If you can't reach the old network, hold the yellow button for **ten seconds**. This temporarily starts first-time setup and keeps your saved networks. If Ethernet is connected, unplug it first to use the temporary Wi-Fi network.

**Save and restart** saves changes from both pages. **Exit without saving** discards them. Setup closes after five minutes or when the game loader starts. Restart the console to open it again after launching a game.

## Ethernet

Connect a supported USB Ethernet adapter to the Pico2Maple before powering on. Wired networking takes priority. The screen shows the setup address once the router assigns one. Leave the Wi-Fi name blank for a wired-only profile.

The driver recognizes ASIX AX88772 variants and AX88179. The USB identifiers are `0B95:7720`, `0B95:772A`, `0B95:772B` and `0B95:1790`. Manufacturers sometimes change chips without changing the product name.

## Which address do I use?

| Task | Address |
|---|---|
| Open settings, receive logs or serve patches | The adapter address shown on the screen |
| Forward a port for a game | The Dreamcast address under **Dreamcast Settings**, usually ending in .98 |

Start with **DHCP**. Your router gives the adapter an address automatically. Keep the Dreamcast address free for games. If another device already uses it, choose a free address under **Static IP / manual port forwarding**. Keep it outside the range your router assigns automatically. Saving tests the address and router connection.

For Alien Front Online hosting, forward **UDP 7980** to the Dreamcast address. Alternatively, choose **DHCP + UPnP** to let the adapter request that port while playing. Some routers decline requests for a different device address. Use a manual rule in that case. Avoid exposing the adapter's settings or patch server to the internet.

Games using the broadband adapter normally keep their own static address or DNS settings. Choose **Force adapter configuration** if you want them to use the adapter's settings instead.

## Where settings are saved

A configured Pico2Maple card takes priority. Otherwise the adapter can use its own memory. The setup page shows where changes will be saved. Removing the card does not copy its settings. Power off before inserting or removing it.

Use setup only on a trusted network. The browser connection uses HTTP. Keep the card, backups and logs private. Dreamcast Now sharing is optional. Leave it off if you don't want to send presence information.
