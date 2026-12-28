# Direct Wi-Fi

**Split-address diagnostics** — [SD and dual-boot builds](SD-CONFIG.md#separate-lan-addresses) give the Pico a separate DHCP lease. Use the Dreamcast address for game forwards. The original templates below use a shared address.

Use this mode to play Quake III or Alien Front Online without a DreamPi. The Pico answers Hayes commands, negotiates PPP with the Dreamcast and sends TCP and UDP traffic through its own Wi-Fi interface.

## Experimental USB Ethernet in source builds

The Pico 2 W Direct source build enables `M2W_USB_ETH` by default. Use the [local build instructions](BUILD.md) and configure the resulting Direct template with your usual Wi-Fi fallback settings. The bundled public template predates this feature. The DreamPi bridge build is unchanged.

The driver probes one native full-speed USB host port for a vendor-specific ASIX interface with two 64-byte bulk endpoints. It recognizes VID 0B95 with PIDs 7720, 772A and 772B for integrated-PHY AX88772/A/B devices. PID 1790 is accepted only with bcdDevice 0300 for the AX88772D. Other revisions, USB hubs and CDC interfaces are outside this test. Brand names alone cannot establish compatibility. The register and framing references are the [Linux ASIX driver](https://github.com/torvalds/linux/blob/master/drivers/net/usb/asix_devices.c) and [ASIX vendor driver](https://github.com/ASIXElectronics/asix-usb-nic-linux-driver/blob/main/ax88179a_772d.c).

Disconnect the dongle and console before flashing. Disconnect the PC, attach the dongle directly with a live Ethernet cable, then start the console. The OLED shows ETH for wired operation. With no device the probe waits about 1.5 seconds. A recognized device has up to nine seconds from probe start to establish link. Otherwise the firmware selects Wi-Fi for this boot. DHCP failure after wired selection does not switch interfaces. Unplugging USB or switching interfaces requires a restart.

The selected interface carries all Direct traffic and uses the same LAN configuration. Use the dongle MAC for DHCP reservations. If the IP changes, check forwarding rules and any debug server source filter. The debug line `USB net=` shows the selected interface, VID/PID, revision, initialization step, error flag and wired TX, RX and malformed transfer counts. Check for a heartbeat on the PC before testing a game. Modem speed and Maple framing remain unchanged.

Run the compiler command at the top of [test_asix.c](tests/test_asix.c) to simulate USB transfers. Physical compatibility and latency still need measurement.

## LAN setup

Choose the Pico's Wi-Fi configuration after choosing Direct Wi-Fi. Leave the console's dial-up IP on automatic. No game repatch is needed when switching modes.

1. **Static IP + manual port forwarding or DMZ** works with existing DreamPi forwards. Enter your router's LAN IPv4 address and subnet mask (default /24). The script suggests the same first three octets ending in `.98` when valid. Change it if your DreamPi used another address. Exclude the chosen IP from the DHCP pool and make sure no device or active DreamPi session uses it. The Pico checks for ARP conflicts on each join, but a sleeping device may go undetected. Configure the router yourself. Prefer a single game rule because DMZ exposes unrelated ports too.
2. **DHCP + UPnP** requests only UDP 7980 when Alien Front Online contacts its server. Use this on a trusted LAN with UPnP already enabled. Quake III sends no mapping requests.
3. **Plain DHCP** is the default. It leaves the router alone. For manual forwarding, reserve the Pico address on the router.

Command-line equivalents are `python3 configure.py direct --network static --gateway ROUTER_IP`, `--network upnp` and `--network dhcp`. Replace ROUTER_IP with the router's address. With an explicit gateway, static mode defaults to /24 and .98. Override with `--netmask` and `--ip` as needed.

### UPnP limits

The Pico queries the DHCP gateway before adding a mapping. It leaves reported existing rules in place. A matching rule shows **PORT ALREADY SET**. A different destination shows **PORT CONFLICT 7980**. Some routers hide manual forwards from UPnP, so use static mode if you already have a rule. The Pico requests a 600-second lease, verifies the mapping and rechecks ownership before renewal. On hangup it stops renewing and lets the lease expire. It never requests a permanent rule or sends a delete.

Discovery and control require a compatible IPv4 UPnP IGD gateway with HTTP endpoints on its own IP. Unsupported replies, timeouts or refused leases can show **MANUAL UDP 7980**. Use a manual forward in that case. A verified router entry does not prove Internet reachability through another NAT.

## Optional LAN diagnostics

Run `python3 debug_server.py --bind PC_IP --pico PICO_IP` on a trusted LAN. Substitute the two LAN IPv4 addresses. On Windows use `py -3` in place of `python3`. Allow inbound UDP 47980 from the Pico on the PC if needed. No router rule is required for diagnostics.

Add `--debug-host PC_IP` to the direct setup command and flash `dist/PRIVATE-Direct-Debug.uf2`. Bridge setup accepts the same option and writes `dist/PRIVATE-Bridge-Debug.uf2`. See [flow control](PROTOCOL.md#required-flow-control) for the FLOW counters. Ordinary setup leaves diagnostics off. Reflash your ordinary private file to disable them. The debug destination must be on the same subnet. By default the PC only listens and logs. The separate [paired catalog build](game/shared/CATALOG.md) adds an opt-in --patches directory to serve authenticated updates. Diagnostics are plaintext, unauthenticated and may include peer addresses. Keep the logs private.

The receiver saves timestamped files in `logs/` next to the script. Start it before connecting, reproduce the problem once, wait a few seconds and press Ctrl+C. Expect a status line at least every two seconds while connected. Counters run from boot. During AFO, compare the increases around a failed attempt.

| Field | Meaning |
| --- | --- |
| tx | Outbound console UDP packets accepted by lwIP during PPP |
| wifi7980 | Incoming IPv4 UDP packets seen for 7980 before UDP validation |
| rx7980 | Packets that reached the 7980 socket callback |
| ppp7980 | Packets accepted for PPP output, with no confirmation of receipt by the game |
| drop | Observed UDP forwarding failures and filter drops |
| tcpdrop | Rejected TCP packets, table exhaustion or output errors. See individual event lines. |
| loglost / senderr | Debug queue overflow and local log send errors |

Each event shows milliseconds since boot, remote endpoint, console and adapter ports, payload length and result. TCP events cover every destination with data, connection flags or errors. Look for TCP_SYN_TX and TCP_SYN_RX to identify attempted connections and their replies. TCP_NO_FLOW means the packet matched no live translation. TCP_TABLE_FULL means no inactive entry was available. IP_UNSUPPORTED reports the IP protocol number in rc. UDP event lines show individual stages of the same packet. Missing sequence numbers can also indicate lost log datagrams. The sender limits traffic to ten batches per second and excludes packet contents, dial strings and Wi-Fi credentials.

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

The virtual ISP requests PAP during LCP. If the game accepts, the Pico acknowledges any well-formed local login before starting IPCP. A game that rejects the PAP option can continue on the same call. PAP is a compatibility exchange and provides no access control. Use dummy ISP credentials. The Pico does not forward these credentials to the VPN or include PAP payloads in PPP debug records.

This follows the local login approach in DC-PicoLink (commit 6d81cf9). To diagnose a stall, check for a PAP request and matching acknowledgement before the first Pico IPCP request.

Direct and VPN firmware negotiate Van Jacobson (VJ) TCP header compression independently in each direction. This applies only to TCP/IPv4 on the PPP link. The Pico uses lwIP's VJ codec and resets its slot history on IPCP renegotiation. Games can reject compression and continue with ordinary IPv4.

For Power Smash, the Pico initially offers `0206002d0f01`. The game's Configure-Nak requests `0206002d0f00` (16 slots with an explicit slot ID). Expect a revised request with that value, Configure-Ack in both directions and `PPP_UP`. A single Nak is expected.

The Pico gives the console 10.77.0.2 and uses 10.77.0.1 for the PPP peer. It advertises a DNS resolver through IPCP and proxies UDP DNS addressed to the PPP gateway to **46.101.91.123**, the [Dreamcast Live recommendation for US Quake III](https://dreamcastlive.net/connection-guide/). Games that explicitly send DNS to another server now reach that address. To change the advertised resolver, run `python3 configure.py direct --dns ADDRESS` and reflash. The optional `--reuse-wifi` flag copies only Wi-Fi settings from a previously generated bridge UF2 in dist.

The game queries two master names on UDP 27950 using protocol 43. During testing, the old Sega name returned NXDOMAIN and `master.quake3arena.com` returned a server list through the community resolver. The Pico resolves the master at runtime. A network that intercepts or blocks UDP port 53 can interfere. If the LED stays steady but the browser is empty, try a known compatible server address through **More**.

## Limits

Direct mode handles outbound IPv4 unicast TCP and UDP on the LAN and Internet. It uses the Pico's Wi-Fi address for source NAT. The only game-specific destination rewrite is [AFO's original lobby](game/ALIEN_FRONT.md) on TCP 8080. The console keeps TCP sequencing, options, payloads and retransmission. The Pico verifies checksums and matches replies by remote address, remote port and translated port. It tracks 64 TCP connections on ports 40960 through 49151. Idle handshakes expire after four minutes and established flows after two hours and four minutes. RST frees a mapping. After both FINs, the remaining ACKs have up to 30 seconds unless table pressure reclaims the closed entry. A full live table rejects new connections.

UDP supports up to 1,472 payload bytes per datagram and 24 local mappings. Active mappings have priority over new source ports. Each remembers up to 128 remote address and port pairs for 120 seconds. Replies must match a recent destination except for AFO gameplay traffic on UDP 7980 during an active AFO session. A full list evicts the least recently contacted destination. Outgoing UDP packets with invalid nonzero checksums are dropped. IPv4 packets with omitted UDP checksums are accepted. Disconnecting clears the mappings.

ICMP forwarding, fragmented IPv4, IPv6, multicast, broadcast discovery and general unsolicited inbound hosting are outside this proof of concept. After Wi-Fi loss the Pico retries association automatically. Hang up and dial again after the LED resumes blinking. The previous PPP session cannot resume. The game retains its dial-up rate settings. To switch to DreamPi, flash the bridge build and follow the [bridge guide](DREAMPI.md).
