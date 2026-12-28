# Potential roadmap

These are proposals. [PROTOCOL.md](PROTOCOL.md) describes the current wire formats. Keep existing modem, Ethernet and package clients working without negotiation. Native games should be able to use a compatible adapter without OpenMenu or a patch server.

## First milestone - session requirements

Use one session description for native games and loader-supplied patch manifests. Start with a small capability query and an asynchronous service request. Keep current data formats and the normal Maple cadence.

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

## Parallel investigation - UT latency at 60 Hz

Compare a real BBA, physical modem through DreamPi, Maple modem and Maple Ethernet on the same server, map and similar player load. Record in-game ping, jitter, packet loss and lobby ping separately. Measure median and tail latency from individual samples where possible. Window averages cannot establish packet percentiles.

Measure game queue wait, Maple submission, adapter queue residence, UDP output duration, response wait, DMA completion and game delivery separately. Investigate long Wi-Fi upload stalls with per-packet logging on and off, then repeat over USB Ethernet. Correlate delays with lost debug records and network loop stalls. Test batching where queue data supports it. Maintain normal polling and verify controllers and VMUs under load.

## Later candidates

| Area | Direction |
|---|---|
| Diagnostics | Structured errors, asynchronous events, queue and latency counters, optional debug messages and OLED progress with firmware priority. |
| Native networking | Start with UDP datagrams, then TCP, asynchronous DNS and raw streams. Evaluate raw IP for games with their own stack. Retain virtual modem and Ethernet. |
| Scheduling | Multiplex bounded channels with independent credit, retries, cancellation and fair scheduling. Allow opt-in replacement of stale real-time datagrams. Preserve reliable ordering. Negotiate transfer sizes and test batching before raising limits. |
| Services | Public address discovery, port leases, time synchronization, link quality, opt-in presence and adapter-managed TLS with certificate validation. |
| SDK | Publish a portable C API, KallistiOS integration, bare-metal and WinCE bindings, discovery, UDP echo, multiplayer, TCP and diagnostics examples. Evaluate a KOS network interface driver. |
| Interoperability | Publish wire examples, test vectors, an offline peer and conformance tests for other adapter implementations. Test legacy fallback, malformed requests, constrained hardware and all expansion slot configurations. |
