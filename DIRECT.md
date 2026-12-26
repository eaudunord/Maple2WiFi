# Direct Wi-Fi

Use this mode to play Quake III or Alien Front Online without a DreamPi. The Pico answers Hayes commands, negotiates PPP with the Dreamcast and sends UDP traffic through its own Wi-Fi interface.

## LAN setup

Choose the Pico's Wi-Fi configuration after choosing Direct Wi-Fi. Leave the console's dial-up IP on automatic. No game repatch is needed when switching modes.

1. **Static IP + manual port forwarding or DMZ** works with existing DreamPi forwards. Enter your router's LAN IPv4 address and subnet mask (default /24). The script suggests the same first three octets ending in `.98` when valid. Change it if your DreamPi used another address. Exclude the chosen IP from the DHCP pool and make sure no device or active DreamPi session uses it. The Pico checks for ARP conflicts on each join, but a sleeping device may go undetected. Configure the router yourself. Prefer a single game rule because DMZ exposes unrelated ports too.
2. **DHCP + UPnP** requests only UDP 7980 when Alien Front Online contacts its server. Use this on a trusted LAN with UPnP already enabled. Quake III sends no mapping requests.
3. **Plain DHCP** is the default. It leaves the router alone. For manual forwarding, reserve the Pico address on the router.

Command-line equivalents are `python3 configure.py direct --network static --gateway ROUTER_IP`, `--network upnp` and `--network dhcp`. Replace ROUTER_IP with the router's address. With an explicit gateway, static mode defaults to /24 and .98. Override with `--netmask` and `--ip` as needed.

### UPnP limits

The Pico queries the DHCP gateway before adding a mapping. It leaves reported existing rules in place. A matching rule shows **PORT ALREADY SET**. A different destination shows **PORT CONFLICT 7980**. Some routers hide manual forwards from UPnP, so use static mode if you already have a rule. The Pico requests a 600-second lease, verifies the mapping and rechecks ownership before renewal. On hangup it stops renewing and lets the lease expire. It never requests a permanent rule or sends a delete.

Discovery and control require a compatible IPv4 UPnP IGD gateway with HTTP endpoints on its own IP. Unsupported replies, timeouts or refused leases can show **MANUAL UDP 7980**. Use a manual forward in that case. A verified router entry does not prove Internet reachability through another NAT.

## Alien Front Online

Use the [AFO instructions](game/ALIEN_FRONT.md) for the game patch, router rule and server override. The direct firmware filename retains Quake III for compatibility. Both games use this same firmware.

## Quake III setup

1. [Apply the game patch](patches/README.md), then follow the [firmware setup](README.md). Choose **1** for Direct Wi-Fi and flash `dist/PRIVATE-QuakeIII-Direct.uf2`.
2. Use port D for the Pico and A for a normal controller. No other network service is needed.
3. Choose **Internet Game**. Use the normal dial-up account and automatic client IP. The local peer requires no real ISP credentials.
4. Refresh the browser and join a server. After playing, disconnect and try a second dial.

| LED | Meaning |
| --- | --- |
| Slow blink | Wi-Fi connected, waiting for the Maple session |
| Fast blink | Session open, PPP still negotiating |
| Steady | PPP up. Server availability is a separate check. |

## DNS and server discovery

The Pico gives the console 10.77.0.2 and uses 10.77.0.1 for the PPP peer. It forwards UDP DNS traffic to **46.101.91.123**, the [Dreamcast Live recommendation for US Quake III](https://dreamcastlive.net/connection-guide/). To change the resolver, run `python3 configure.py direct --dns ADDRESS` and reflash. The optional `--reuse-wifi` flag copies only Wi-Fi settings from a previously generated bridge UF2 in dist.

The game queries two master names on UDP 27950 using protocol 43. During testing, the old Sega name returned NXDOMAIN and `master.quake3arena.com` returned a server list through the community resolver. The Pico resolves the master at runtime. A network that intercepts or blocks UDP port 53 can interfere. If the LED stays steady but the browser is empty, try a known compatible server address through **More**.

## Limits

This mode supports unfragmented IPv4 UDP, up to 1,472 payload bytes per datagram. It has 12 local UDP port mappings. Each remembers up to 128 remote address and port pairs for 120 seconds. Replies must match a recent destination except for AFO gameplay traffic on UDP 7980 during an active AFO session. A full list evicts the least recently contacted destination. Outgoing UDP packets with invalid nonzero checksums are dropped. IPv4 packets with omitted UDP checksums are accepted. Disconnecting clears the mappings.

General TCP forwarding outside the AFO redirect, ICMP, fragmented IPv4, broadcast discovery and general hosting are outside this proof of concept. After Wi-Fi loss the Pico retries association automatically. Hang up and dial again after the LED resumes blinking. The previous PPP session cannot resume. The game retains its dial-up rate settings. To switch to DreamPi, flash the bridge build and follow the [bridge guide](DREAMPI.md).
