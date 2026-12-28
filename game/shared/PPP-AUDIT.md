# Direct PPP and ChuChu Rocket! gameplay audit

## Hardware evidence

The gameplay dial at 11:13:39.937 was followed by a PPP listener at 11:13:40.438. The Pico queued ten 46-byte LCP Configure-Requests, each six seconds apart with the same identifier and options. The last state sample reported phase 6 (establish), LCP 6 (Request-Sent), IPCP 0 (initial), 460 outgoing serial bytes and zero incoming PPP bytes. The server dropped the link at 11:14:40.438 with lwIP PPPERR_CONNECT. The host test reproduced this sequence with a silent peer. The specific number of wire bytes depends on escaping.

Outgoing here means queued by the Pico. That counter alone cannot confirm DMA completion, delivery to the Dreamcast callback or consumption by the game. The previous browser session established PPP, received a DNS response, then had four 44-byte TCP packets rejected by the old TCP_INVALID check. That log cannot establish the reason for rejection.

## Gameplay correction

In the working US SCIF executable, file offset 0x168234 loads the third DTE callback. The receive handler at 0x167ff6 tracks CONNECT against the string at 0x168518. The timer at 0x1680a2 issues a one-time 0xb0 status before handing data to the receive callback. The initial Maple gameplay replacement omitted this notification. The browser uses a different carrier path.

Revision 2 restores this callback in ChuChu gameplay only. It recognizes CONNECT across Maple frames and invokes the callback from the timer. It resets on DTE open. The gameplay driver occupies 2452 wire bytes, CRC32 86068c26. The browser remains 3000 bytes, CRC32 1b0dd18e. The aligned browser transfer and compact header copy free enough space for the new code. The previous Catalog 01 loader, firmware and pairing are compatible with the served update.

Flycast ran the compiled SH-4 open, Maple finalizer and timer functions with simulated replies and a recording callback. A split CONNECT followed by a duplicate produced one status per open across two opens. This does not verify the real game's response, physical bus timing or server login.

## PPP implementation and limits

* The Pico terminates async IPv4 PPP using the bundled lwIP PPPoS server. The Direct modem front end responds to a limited set of Hayes commands. After dial it emits CONNECT 115200 and starts PPP on the first non-CR/LF byte or after 500 ms. This is not a full Hayes modem. No separate login script is run.
* lwIP owns serial escaping, ACCM, 16-bit FCS verification, protocol dispatch and the LCP and IPCP state machines. The negotiated link starts with a default MRU of 1500. The observed LCP request offers async map zero, magic number, protocol field compression and address/control compression. No authentication option was requested. Active periodic Echo probes are disabled. Incoming Echo-Requests can still receive replies. The configured timeout is six seconds, with ten configure transmissions, two terminate transmissions and five NAK loops.
* The build disables PAP, CHAP, MS-CHAP, EAP, VJ, CCP, MPPE, IPv6 and IPv6CP. Logging PAP/CHAP headers does not enable authentication. Peers requiring these features need additional support. These settings do not explain the absence of inbound bytes in the gameplay trace.
* IPCP sets the adapter to 10.77.0.1, offers the console 10.77.0.2 and supplies the configured resolver in both DNS slots. Forwarding supports selected IPv4 traffic through UDP mappings and TCP NAT. ICMP forwarding, fragmented IPv4 reassembly and arbitrary IP protocols are outside this implementation. The link is separate from the adapter's LAN address.
* Revision 2 firmware handles permitted trailing PPP padding before TCP/UDP validation. It retains IPv4 and transport checksum, length and port checks. It observes lwIP link-down events during IPCP renegotiation so stale bindings are cleared before IPv4 resumes. Neither correction establishes why the earlier browser frames failed.
* On the diagnostic firmware, PPP_CTL is a passive pre-validation trace. It does not certify FCS validity. Only negotiation option bytes are printed for LCP/IPCP codes 1 through 4. A stream may contain incomplete frames. The revision 2 firmware also reports pending downlink bytes and age of the last Maple poll. An empty queue still cannot prove the game consumed the last reply.

## Regression coverage

The sanitized host tests ran real lwIP peers over in-memory serial queues. They checked split input, escaped identifier, bad FCS, Echo-Reply, Code-Reject, Protocol-Reject, IPCP address and DNS negotiation, renegotiation, silent timeout, teardown, redial, padded TCP SYN, corrupt and truncated packets, concurrent TCP flows and 371 UDP round trips. Protocol tests exercised both Maple DMA byte orders. The carrier_check.c test uses the generated build headers and web.bin. These are targeted checks, not exhaustive protocol certification.

Source reviewed in the Pico SDK included pppos.c, ppp.c, fsm.c, lcp.c, auth.c, ipcp.c and their effective preprocessor settings. Protocol references are [RFC 1661](https://www.rfc-editor.org/rfc/rfc1661.html), [RFC 1662](https://www.rfc-editor.org/rfc/rfc1662.html) and [RFC 1332](https://www.rfc-editor.org/rfc/rfc1332.html).

## Explicit frame delimiters

The Catalog 02 Flags build sets PPP_MAXIDLEFLAG to zero in Direct mode. Both control and IP frames get their own opening and closing 0x7E bytes even when sent in the same clock tick. The previous lwIP default allowed adjacent frames to share one flag within 100 ms. The compatibility cost is one extra byte per formerly shared boundary. No per-title configuration is required. Incoming PPP still accepts either form. The raw DreamPi bridge forwards bytes unchanged.

The regression test failed under the old configuration. It passed with the change, including shared and separate inbound delimiters, escaped 0x7D and 0x7E payloads, and 1472-byte UDP data split at escape boundaries and into Maple-sized chunks. This is independent of the TCP_IP_LENGTH failure. The prior game log established a length mismatch but did not capture frame boundaries. See [RFC 1662 section 4.4.2](https://www.rfc-editor.org/rfc/rfc1662.html#section-4.4.2).
