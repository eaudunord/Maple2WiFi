# Maple transport

The patched game submits a request at the end of its normal Maple DMA list. The adapter responds only to the custom command on port D. Core 1 handles the two-wire Maple link using PIO. Core 0 runs Wi-Fi and either the raw TCP bridge or a local lwIP PPPoS peer. The network loop and bus loop communicate through two 16 KiB rings.

## Required expansion slot independence

Every Maple2WiFi network mode must work with a modem, a Broadband Adapter, a LAN Adapter, or an empty expansion slot. The chosen Maple mode determines the virtual device. Never require an adapter swap, choose a driver from physical slot contents, or fall back to physical networking on failure. Normal boot and RGB-only mode preserve the stock hardware choices.

Check the launcher, game, browser, account utility and every reload. Trace ID readers, driver factories, reset and presence tests, and interrupt and DMA setup before the first network call. Redirect only verified network clients. Leave shared G2 services and unrelated peripherals alone. Validate the image and patch sites before installation. An unrecognized module is unsupported until reviewed.

For each of the four configurations, test cold launch, connect, exchange data, hang up, redial, switch to each secondary executable and return to gameplay. Confirm traffic through the Pico and no physical slot dependency. Record emulator and hardware results separately. A successful boot or an untested configuration does not establish compatibility.

## Required flow control

Every port, browser and secondary executable must implement these rules, including games that leave hardware handshaking disabled.

* Retain unread and unwritten bytes on a short transfer. Signal busy or keep the request pending when capacity runs out. A pending request must retain its original buffer and exact progress until completion or cancellation.
* Advertise only free receive space. Keep polling at zero credit so opposite-direction traffic and acknowledgements can progress. Retry the same outstanding frame unchanged. Advance the transmit cursor exactly once after a valid acknowledgement. Cache replies for duplicate requests.
* Keep storage bounded. Never block Maple or the network poller waiting for a consumer. A stopped game is subject to the session timeout. Close, disconnect and cancellation must not replay stale data into a new session.
* For TCP streams terminated on the Pico, return receive-window space when bytes move into the reliable Maple reply cache. Only retire outgoing data after lwIP accepts it. For translated TCP, the endpoints own the windows. Direct queues up to eight complete inbound TCP or UDP segments in arrival order, with 4096 bytes reserved for PPP control and worst-case escaping accounted for. Overflow can still cause TCP retransmissions or permanent UDP loss.
* Before promoting a patch, exercise a stalled receiver, short transfers, simultaneous traffic, lost replies, full buffers, hangup and redial. Verify exact bytes and progress after the stall. Hardware acceptance includes sustained play under load and browser return where applicable.

Both firmware modes accept `--debug-host`. The FLOW line reports cumulative values since boot. The two ring peaks are bytes. Busy counts refused uploads, zero_credit counts polls with data waiting but no credit, and retries counts cached responses. TCP rx_wait and tx_wait count blocked polls or callbacks. In Direct mode queued counts deferred segments, peak is maximum queue depth, overflow counts rejected packets, fail counts drain errors, flushed counts abandoned packets on teardown and serial_full counts failed serial output attempts. Check changes between samples. Retries and backpressure alone do not imply lost data.

## Frame format

All offsets below refer to bytes in wire order. Multi-byte fields are big-endian. The first four bytes form the Maple header.

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 1 | Payload length in 32-bit words, excluding the Maple header and XOR |
| 1 | 1 | Source, 0xC0 for a request or 0xE0 for a reply |
| 2 | 1 | Destination, 0xE0 for a request or 0xC0 for a reply |
| 3 | 1 | Command, 0x80 for a request or 0x81 for a reply |
| 4 | 2 | Nonzero session ID |
| 6 | 2 | Sequence number, starting at zero |
| 8 | 1 | Operation, 1 open, 2 exchange, 3 close |
| 9 | 1 | Actual data length, 0–192 |
| 10 | 1 | Console receive credit, 0–192, echoed in the reply |
| 11 | 1 | Protocol version 1 |
| 12 | variable | Serial bytes padded with zeros to a word boundary |
| Last | 1 | XOR of preceding bytes, including padding |

One request may be outstanding. The game advances its transmit queue only after a matching acknowledgment. A missing response causes a retry. The adapter caches the most recent reply so a lost reply does not duplicate outbound bytes. Exchange can carry data in both directions. Only the indicated byte count is delivered. Open and close use zero data bytes and zero credit. Only byte-identical retries receive the cached reply. Close discards unread inbound bytes so the adapter can finish draining outbound traffic. A repeated close can still receive its final acknowledgment. A new open after timeout or link loss creates a fresh session even if the console reuses the previous ID. After accepting CLOSE, the Pico drains bytes already received even if the console never requests the acknowledgment again. The ten-second fallback measures missing Maple polls, independent of PPP traffic.

## Direct modem teardown

The Direct firmware accepts ordinary LCP termination and treats Maple CLOSE as a physical hangup even if no LCP Terminate-Request arrived. A peer that only closes IPCP can renegotiate it. A game dropping its modem line need not synthesize a PPP handshake.

Direct mode also recognizes +++ followed by ATH, ATH0, ATZ or ATZ0 and a carriage return at the start of the data stream or just after a PPP flag. The recognizer tracks split commands and skips packet interiors. Bare pluses do not disconnect. After one second of quiet following the escape the adapter can acknowledge it before the command. A redial queued after hangup waits for the old PPP control block to be released.

A running Direct PPP call tests LCP Echo-Reply support starting 1.5 seconds after link-up. Three unanswered discovery requests disable this check for that call. Once a peer has replied, 15 seconds without console serial input triggers an echo. Three consecutive 10-second misses after Maple consumes the probes cause carrier loss and allow redial. A blocked receive queue pauses probing. Any console serial input resets the idle timeout. Empty Maple polls and inbound Internet packets do not. This check leaves the raw DreamPi bridge and Ethernet sessions alone.

PPP_WATCH reports console idle time, echo support and outstanding work. Look for LCP_ECHO_OK, LCP_ECHO_UNPROVEN or LCP_ECHO_LOST in the debug log. Clients that continue answering PPP after leaving a game still require an explicit hangup or loss of Maple polling.

Debug events distinguish MAPLE_CLOSE, MODEM_HANGUP, MAPLE_REOPEN and MAPLE_TIMEOUT. PPP_DOWN reports the network lifecycle separately. The DreamPi bridge continues forwarding the raw serial stream.

## Quake III integration

The US executable loads at 0x8C010000. Subtract the base to obtain a file offset.

| Address | Purpose |
| --- | --- |
| 0x8C052794 and 0x8C052798 | Select the modem path |
| 0x8C127740, 0x8C127744, 0x8C127748 | Redirect DTE Open, Close and SetEvent |
| 0x8C128CB0 | Replace the automatic list finalizer called at 0x8C128C50 |
| 0x8C14FD00–0x8C150C93 | Replacement driver and state within the previously used modem region |

Open saves the two stock transfer callbacks and installs the timer pump through 0x8C1323E0. The timer respects callback byte counts and retains partial transfers in 512-byte queues. Close removes the timer, pumps once and requests asynchronous drain. A stopped polling loop or immediate reopen can lose final bytes. SetEvent reads the stock line configuration on mask 0x20. Dropping DTR requests a drained Maple CLOSE without unregistering the timer. A later assertion starts a fresh session after the CLOSE acknowledgment. RTS changes alone do not hang up.

The stock code checks for idle DMA, takes its lock, builds the list, sets MDSTAR and starts DMA. The hook reads the context pointer at 0x8C53B168. The last descriptor and word count are at offsets 0xFCC and 0xFD8. The two list bases and active index are at 0x10A8, 0x10AC and 0x10B8. If there is enough room, the hook appends a port D descriptor and moves the end flag. Otherwise it leaves the existing list terminated. The reply buffer is 32-byte aligned and accessed uncached. No separate DMA transfer or interrupt chain is installed.

## Limits and porting

At 60 successful polls per second the payload ceiling is 11,520 bytes per second in each direction. This is an upper bound. The additional transaction can delay DMA completion for other peripherals. Actual timing, frame cost and behavior under heavy VMU traffic have not been measured.

The reserved memory still has references from stock modem code. Its reuse depends on the original physical modem paths remaining inactive. Recheck all addresses, ownership, callbacks, cache handling and list capacity for another game or revision. Another adapter implementation would also need to match the wire protocol, retry handling, pin mapping and response timing.

## Experimental Direct extensions

Version 3 selects virtual Ethernet at OPEN and stays fixed through CLOSE. DATA carries a stream of big-endian 16-bit lengths followed by 14 to 1514 Ethernet bytes without FCS. Lengths and frames can span polls. Sequence, credit, duplicate suppression and the 192-byte limit still apply. A final incomplete record is discarded on close. The Pico serves DHCP and gateway ARP on this link only. The guest uses 10.77.0.2/24 with 10.77.0.1 as gateway and DNS proxy.

With timing enabled and a debug destination configured, a version 1 OPEN reply can advertise 0x54 in byte 10. The UT modem resident can then send version 2 DATA with a four-byte big-endian timing sample after the padded payload when at most 188 bytes are in use. The three 10-bit fields from low to high are TX, RX and pump. Zero means absent, otherwise subtract one and multiply by 163.84 microseconds. A field of 1023 may be saturated. The reply remains version 1.

The debug server receives LATENCY_US roughly every two seconds. Triples are sample count, mean and maximum in microseconds. Poll measures intervals between newly accepted DATA requests. UDP out measures final upload to local UDP send completion, excluding ambiguous PPP batches. UDP in measures receipt at the Pico to selection of the last byte for a Maple response. Neither measures server RTT. The modem additionally samples pump intervals, first buffered game TX to Maple submission and consumed Maple response to first game RX acceptance. Missed counts dropped poll records since startup. Skipped and clipped counts cover the reporting interval.

### Wide Ethernet and lobby telemetry

Version 4 uses the same Ethernet record format and stop-and-wait sequencing as version 3. Both endpoints select 4 at OPEN. Bytes 9 and 10 are a big-endian payload byte count (0 through 512) on requests and replies. OPEN and CLOSE carry zero bytes. Each DATA request grants 512 bytes of receive credit through a dedicated 544-byte DMA buffer. The resident consumes the previous reply before advancing the sequence. The Pico retains unsent data and replays cached responses on duplicate requests. A full request needs 133 words of Maple list space including the descriptor. The firmware still accepts older formats. Deploy the new firmware before using the new broadband resident.

LOBBY_US records correlate eight-byte UDP requests to the first reply on the same guest port and remote address/port within five seconds. Status 1 identifies the exact GameSpy `\status\` request. Other eight-byte candidates have status 0. This is a timing heuristic. An unanswered request or missing next poll may produce no record. No packet contents are logged.

- v identifies the transport version. bytes counts reply UDP payload, wire counts bytes added to the downstream ring and chunks counts accepted Maple DATA responses carrying those bytes.
- upload measures from acceptance of the last matched upload to the Pico UDP send call (na if unmatched).
- net measures from that call until the return UDP callback. It includes Wi-Fi and server time.
- wait ends when the Pico selects the last reply byte for Maple. next runs from selection until the next accepted DATA request, including DMA, game-side processing and polling delay.
- total is net + wait + next in microseconds. It excludes upload, pre-submission game time and subsequent game processing. Compare against the displayed lobby ping separately.

### UT transmit diagnostics

The UT broadband diagnostic uses v4 OPEN, CLOSE and replies. DATA requests use marker 5 with the same 16-bit byte count and a 16-byte trailer following the padded payload. Old firmware will reject these requests. The Pico removes the trailer before Ethernet reassembly. The four big-endian words stay fixed across retries. They contain TX submission ticks, busy wait ticks, RX dispatch ticks and a packed queue snapshot (depth in bits 31–24, first waiting frame length in 23–8, rejected driver sends in 7–0). The source clock is UT's descending TMU0. One tick represents 1.28 microseconds. Zero duration samples are omitted. Rejections are measured modulo 256 per snapshot.

UT_DC_US summarizes accepted requests about every two seconds. The three time fields give sample count/mean/maximum in microseconds. submit measures acceptance by the patched transmit driver to first inclusion in the Maple list. busy times the first frame queued behind a pinned TX until the driver accepts that waiting frame. It cannot time later frames in a deeper backlog. rx measures entry into reply processing to the last complete Ethernet frame's handoff to the stock driver in that transaction. It excludes the time for DMA itself.

tx_polls counts nonempty uploads, including continuations. queued_polls counts samples with a nonempty stock queue. depth_max is the peak number waiting, excluding the active frame. fit counts nonempty uploads with room for the entire next queued frame and its two-byte length. Compare fit to tx_polls during sustained gameplay. This is an opportunity estimate, not a measurement of savings. No queued packets are removed or batched. rejects counts refusals by the patched send callback, not packet loss or stock queue overflow.
