# Ideas for future releases

The [SDK preview](sdk/README.md) already lets a game use the adapter directly. The ideas below would give games more control over how they connect. See the [protocol reference](PROTOCOL.md) for what works today.

## Let a game ask for the connection it needs

Suppose a game needs a VPN to reach a private lobby. It should be able to ask the Pico whether that route is available, show progress and let the player cancel. It shouldn't freeze the controller while it waits.

Use the same request for a new game and a patch loaded from a manifest. Keep the existing modem, Ethernet and patch formats working for older games. A native game should work without openMenu or a patch server.

1. **Discover.** Return supported protocol versions, interfaces, services, link state and limits for payloads, queues and sockets. Leave any active session alone.
2. **Request.** Supply a game ID, interface and service preferences. Each service can be required, preferred, optional or disabled. Distinguish unsupported features, policy denials and temporary failures. A required VPN must block transmission until the route is ready.
3. **Prepare.** Return a session generation and per-service results. Poll for progress, effective settings and negotiated limits. Bound setup time and allow cancellation. Never wait for DNS, DHCP, port mapping or VPN setup in a Maple callback.
4. **Open.** Bind the settings to the intended game and transport. Define a one-use handoff to a legacy OPEN with expiry, interface checks and cancellation on normal boot. Use explicit session handles for native clients. Cover browser and secondary executable transitions.
5. **Close.** Drain or cancel pending operations, invalidate old handles, release only mappings created by this session and end presence. Cover DTR drop, explicit close, timeout, game restart, adapter reset and duplicate requests. A lost reply must never create a second socket or mapping.

Use a compact, versioned binary encoding with bounded lengths and skippable optional fields. Keep a human-readable authoring format in the package tools. Validate the whole manifest before requesting services. Define fallback for older loaders and firmware. Report unmet requirements before launch.

| First trial | Request | Acceptance check |
|---|---|---|
| Sega Rally 2 JP | Raw TCP after dial, endpoint and TCP_NODELAY | Binary data survives CONNECT, hangup and redial without PPP. |
| Power Smash | Required VPN and public address lookup | The game uses the correct address. A failed VPN blocks the affected session and reports why. |
| Alien Front Online | UDP 7980 on the game address | Preserve manual forwards. Check inbound reachability separately from mapping success. |
| Unreal Tournament | Virtual Ethernet, wide transfers and timing | Preserve RGB and broadband gameplay. Compare lobby and match latency separately. |

Keep permanent settings under user control. Games may request temporary DNS, addressing, routes, endpoint redirects, VPN profiles, port mappings and DCNow presence within user policy. Keep management and game addresses separate. Exclude credentials, arbitrary SD access, DMZ controls, configuration writes and firmware installation from the game API.

## Why does Unreal Tournament feel slow at 60 Hz?

Compare a real BBA, physical modem through DreamPi, Maple modem and Maple Ethernet on the same server, map and similar player load. Record in-game ping, jitter, packet loss and lobby ping separately. Measure median and tail latency from individual samples where possible. Window averages cannot establish packet percentiles.

Measure game queue wait, Maple submission, adapter queue residence, UDP output duration, response wait, DMA completion and game delivery separately. Investigate long Wi-Fi upload stalls with per-packet logging on and off, then repeat over USB Ethernet. Correlate delays with lost debug records and network loop stalls. Test batching where queue data supports it. Maintain normal polling and verify controllers and VMUs under load.

## F355 Challenge link cable

The existing F355 modem and browser package does not support link races. The cable mode needs a raw peer service. Keep local cable mode available and request the online service only for a matchmaking session. The direct and VPN choices must apply to discovery, matchmaking and peer traffic together.

The US game's racing update contains a 34-byte control record and a 158-byte state record. At one update per video frame, a 192-byte exchange has no capacity to catch up after a missed poll. Test two updates per direction in a dedicated 384-byte exchange with explicit credit and receive space. Keep the normal poll rate and skip insertion when the game's Maple list lacks space. Retain complete records, sequence numbers, duplicate suppression and the stock link buffers.

The Netlink peer reads at most 1,024 bytes per datagram. Four 192-byte records fit with separators and decimal sequence numbers. Five can exceed that limit. Test gaps longer than the history, binary data containing separators, name exchange, timeout, exit and rematch before enabling the service. Never interpret a racing packet as a modem command.

The SCIF version extends the executable beyond its original file size. A live package must relocate the added code and adapt the serial calls. Verify browser returns, controller and VMU operation, then compare two consoles and a mixed DreamPi pair.

The [offline peer replay](tools/netlink/test_peer.c) exercises a 384-byte exchange with the Maple handler. Build it with `cc -std=c11 -DM2W_LINK_REPLAY tools/netlink/test_peer.c -o /tmp/m2w-peer && /tmp/m2w-peer`. Run again without the define to check that ordinary firmware rejects this experimental request. The echo fixture supplies the endpoint. It cannot verify NAT traversal, matchmaking, VPN routing or real console timing.

An [offline framing prototype](tools/netlink/netlink_wire.h) keeps 796 bytes of connection state plus caller buffers. Run `cc -std=c11 tools/netlink/test_wire.c -o /tmp/m2w-wire && /tmp/m2w-wire` on Linux. The prototype splits outgoing binary delimiters across records. A legacy peer can still send ambiguous bytes. The caller must handle control packets, restrict responses to the matched peer and decide how to recover if an entire history is lost. The firmware does not include this prototype.

## Later candidates

| Area | Direction |
|---|---|
| Diagnostics | Structured errors, asynchronous events, queue and latency counters, optional debug messages and OLED progress with firmware priority. |
| Native networking | Start with UDP datagrams, then TCP, asynchronous DNS and raw streams. Evaluate raw IP for games with their own stack. Retain virtual modem and Ethernet. |
| Scheduling | Multiplex bounded channels with independent credit, retries, cancellation and fair scheduling. Allow opt-in replacement of stale real-time datagrams. Preserve reliable ordering. Negotiate transfer sizes and test batching before raising limits. |
| Services | Public address discovery, port leases, time synchronization, link quality, opt-in presence and adapter-managed TLS with certificate validation. |
| SDK | Test the existing C and KallistiOS preview on hardware. Add a multiplayer example, diagnostics and support for Windows CE and games that run without an operating system. |
| Interoperability | Publish wire examples, test vectors, an offline peer and conformance tests for other adapter implementations. Test legacy fallback, malformed requests, constrained hardware and all expansion slot configurations. |
