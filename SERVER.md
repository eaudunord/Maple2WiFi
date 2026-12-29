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

## Check the active package

With logging enabled, find the game's `PATCH_BUILD` line with `stage=session`. The `build` field contains the first 12 characters of the package SHA-256. Compare it with [SHA256SUMS](patches/packages/SHA256SUMS). The catalog revision and an offer from the server alone cannot tell you which build ran. DCNet can change the in-memory package for Hundred Swords and Rune Jade, so check the route and package label too.

To test a separate folder, append `--package-dir trials` to the server command. The folder replaces the normal package directory for that run. The pairing key and base catalog still come from `--patches`. Remove the option and restart the server to switch back.

For a report, include the game and region, build, route, session number and relevant events. Measure intervals from the Pico's millisecond timestamps. Packet counters accumulate across sessions until reboot. Redact addresses, player details and private paths before sharing an excerpt.

## Game server redirects

The Pico can update [DreamPi’s redirect list](https://shumania.ddns.net/dnat.txt) without a computer or SD card. It starts with its last saved download or the built-in list. Before the game loader starts, the Pico checks for an update while idle. A paired server can supply the list. If one is unavailable, the Pico synchronizes its clock and downloads the file directly over HTTPS. Starting a game takes priority over the download.

A changed direct download is saved in spare flash space. If that space is full, the new list works until restart. The adapter keeps the previous list if the download fails. Your custom Alien Front Online server takes priority. A redirect to a private VPN server requires a matching VPN route.

The optional paired server refreshes its own cache at startup and every six hours. Paired updates stay in Pico memory until restart.

With diagnostics enabled, look for `COMPAT` in the log. Compare counts before and after a test. They accumulate until the adapter restarts.

| Field | What to look for |
| --- | --- |
| `rules`, `updated` | Number of active rules and successful updates |
| `source` | builtin, flash, paired, https (saved) or ram (downloaded without saving) |
| `redirect`, `reverse`, `blocked` | Translated packets, translated replies and unavailable destinations |
| `wan`, `daytona`, `self` | Current public address lookup status, peer fixes and local player fixes |
| `k2` | Incoming 2K2 challenge corrections |
| `syn`, `synpsh` | Outgoing TCP connection requests and those with exactly SYN and PSH set, including VPN traffic |
| `gamespy`, `corrected` | Whether the compatibility fix is enabled and how many requests it changed |

The server also logs `UPNP_MAPPED`, `UPNP_EXISTING`, `UPNP_CONFLICT` or `UPNP_MANUAL` for each attempted mapping. Success confirms a router entry. Test with another player to check reachability.

## Dreamcast Now diagnostics

With sharing enabled, clock synchronization starts at network connection. `DC_CLOCK` can appear before a game starts. `DC_SETUP` starts when the game dials or sends its first complete broadband frame. The Pico waits for a secure connection before answering the dial or processing that frame. `DC_READY` means setup succeeded. On failure or timeout, `DC_BYPASS` lets the game continue without sharing. The timeout is 2.5 seconds, though a running TLS operation can take longer to return.

Loading a game or getting an IP address alone does not publish presence. `DC_TRAFFIC` marks the first forwarded game traffic. The Pico waits for a quiet period of at least 250 ms before sending a presence update. If the secure connection drops, the Pico waits until the next network session to reconnect.

If you enable sharing, the Pico uses the accepted game package to help choose the DNS lookup to report. The package identifier stays local. A recognized lookup takes priority over later unrelated queries. Unreal Tournament and StarLancer both use `master.gamespy.com`. Until a distinct Unreal Tournament hostname is confirmed, that package reports online presence without a game hint. The service decides what appears on the site.

- `DC_DNS_GAMESPY` means the console queried `master.gamespy.com`. `DC_GAME_AMBIGUOUS` means the package suppresses game hints.
- `DC_DNS_MATCH` means a lookup matched the game. `DCNOW` reports the HTTP result. A body size of 74 means a DNS hash was included. Zero means presence only.
- `DC_TLS_OPEN` reports connection setup time in milliseconds in the generic `bytes` field. `DC_TLS_REUSE` means another heartbeat used the existing connection. `DC_TLS_OFFER` means a saved session was offered on a reconnect. The server can still require a full handshake.

## DCNet broadband diagnostics

With debugging enabled, the first 32 Ethernet frames per tunnel generate TAP events. TX means the local TCP stack accepted the frame. RX means the Pico queued a complete frame for Maple. ARP and DNS have separate labels. These events omit guest addresses and payloads.

For `TAP_DHCP_TX` and `TAP_DHCP_RX`, `rc` carries the DHCP message type (1 Discover, 2 Offer, 3 Request, 5 ACK, 6 NAK, 0 unknown). On replies, `lan` adds 1 for a matching transaction ID and 2 for a matching client hardware address. A value of 3 means both matched the last request. `TAP_DHCP_DRAIN` indicates the receive queue advanced through the latest reply. Only the game can confirm it accepted the lease.

[Return to game setup](README.md#4-launch-the-game) · [Wireless updates](OTA.md)
