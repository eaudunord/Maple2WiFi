# Send game patches from a computer

Use this option if you don't have a microSD card in the Pico2Maple or want to try new patches without moving the card. If you already use [patches on a card](patches/packages/README.md), you can skip this guide.

## Prepare your computer

Download and extract the [project ZIP](https://github.com/eaudunord/Maple2WiFi/archive/refs/heads/main.zip). Install [Python 3.10 or newer](https://www.python.org/downloads/). Open a terminal in the extracted folder containing `setup_server.py`.

Run these commands once for a new server.

```sh
python setup_server.py
python -m pip install cryptography
```

This creates a folder named `paired-patches` with the game files and a unique key. Keep that folder private. If you already have one, keep your key and copy new files into its `packages` subfolder.

## Pair the adapter

Find the computer's home network address before connecting to setup Wi-Fi. In the examples, replace **192.0.2.20** with that address and **192.0.2.45** with the adapter address shown after it reconnects to your home network.

**Without an adapter card**, stay in openMenu, disconnect Ethernet and hold the yellow button for ten seconds. Join the temporary Wi-Fi network shown on the adapter. Run this command and enter the displayed key and PIN when prompted.

```sh
python setup_pico.py --pair paired-patches/patch.key --patch-host 192.0.2.20 --ota
```

This replaces the adapter's service settings. Include `--vpn profiles` if you use [VPN profiles](VPN.md) and `--debug-host 192.0.2.20` if you want logs. Omitting these options disables those features. Reconnect the computer and adapter to your home network before continuing.

**With an adapter card**, use a new or backed-up FAT32 card. Insert it in the computer and run the following command. Select the Pico2Maple card carefully. Enable patch downloads when prompted.

```sh
python setup_sd.py --pair paired-patches/patch.key --patch-host 192.0.2.20
```

Eject the card and insert it into the powered-off adapter. The first boot imports the settings. Until that succeeds the card can contain the Wi-Fi password in plain text.

## Start the server

```sh
python debug_server.py --bind 192.0.2.20 --pico 192.0.2.45 --patches paired-patches
```

Keep that window open when launching the game. Allow UDP port 47980 on your home network if your firewall asks. Press **Ctrl+C** to stop the server.

Add or replace files in `paired-patches/packages`. Keep one file per game version. The server reads changes on the next launch. A copy from the server can take priority over a card or cached copy. Only install patches from a trusted source.

[Return to game setup](README.md#4-launch-the-game) · [Wireless updates](OTA.md)
