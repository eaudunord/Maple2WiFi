# Local HTTP patches and diagnostics

Use the [LAN source guide](SETTINGS-TEST.md#test-a-lan-patch) for keys, addresses and setup. From the project directory, run the following with your PC address. Install Python 3.10 or later first.

```sh
python -m pip install cryptography
python patch_http.py --init-key --bind 192.168.0.21
```

Omit --init-key after first use. Copy the displayed base URL and public key into **Advanced > Add source**. Save and restart. Give it priority 1 for local tests. Keep the private key in your profile. To receive logs too, stop the standalone server and use the following with your PC and Pico addresses.

```sh
python patch_http.py --export-only
python debug_server.py --bind 192.168.0.21 --pico 192.168.0.42 --http-site build/local-source
```

Enable UDP debug logging to the PC in Advanced. The combined server restricts HTTP and UDP to the configured Pico. Use --packages trials and a fresh --site directory when exporting a different selection.

## Check the active package

With logging enabled, find the game's `PATCH_BUILD` line with `stage=session`. The `build` field contains the first 12 characters of the package SHA-256. Compare it with [SHA256SUMS](patches/packages/SHA256SUMS). The catalog revision and an offer from the server alone cannot tell you which build ran. DCNet can change the in-memory package for Hundred Swords and Rune Jade, so check the route and package label too.


For a report, include the game and region, build, route, session number and relevant events. Measure intervals from the Pico's millisecond timestamps. Packet counters accumulate across sessions until reboot. Redact addresses, player details and private paths before sharing an excerpt.

## Game server redirects

The Pico can update [DreamPi’s redirect list](https://shumania.ddns.net/dnat.txt) without a computer or SD card. It starts with its last saved download or the built-in list. Before the game loader starts, the Pico checks for an update while idle. The Pico synchronizes its clock and downloads the file directly over HTTPS. Starting a game takes priority over the download.

A changed direct download is saved in spare flash space. If that space is full, the new list works until restart. The adapter keeps the previous list if the download fails. Your custom Alien Front Online server takes priority. A redirect to a private VPN server requires a matching VPN route.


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
