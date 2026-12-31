# How the Dreamcast talks to the Pico

The Dreamcast already checks its controllers several times a second. A patched game adds one more request to the end of that list. The Pico in port D answers a special command. It passes the game's data between the controller cable and your network.

If you're adding networking to a new game, start with the [SDK examples](sdk/README.md). The rest of this page is for writing a driver or reading a log.

| Part | Job |
|---|---|
| Dreamcast | Sends the list of Maple requests using direct memory access (DMA). |
| Pico core 1 | Uses programmable I/O (PIO) to read and write the two Maple wires. |
| Pico core 0 | Handles the network and behaves like the modem or broadband adapter the game expects. |

Two 16 KiB circular buffers carry data between the cores, one in each direction.

## Required expansion slot independence

A player should be able to leave any adapter in the expansion slot, or leave it empty. The patch chooses the device the game sees. If the Pico stops answering, report the failure. Switching to the physical adapter would hide the problem. Normal boot and RGB-only mode keep the game's original hardware choices.

Check the launcher, game, browser, account utility and every reload. Trace ID readers, driver factories, reset and presence tests, and interrupt and DMA setup before the first network call. Redirect only verified network clients. Leave shared G2 services and unrelated peripherals alone. Validate the image and patch sites before installation. An unrecognized module is unsupported until reviewed.

For each of the four configurations, test cold launch, connect, exchange data, hang up, redial, switch to each secondary executable and return to gameplay. Confirm traffic through the Pico and no physical slot dependency. Record emulator and hardware results separately. A successful boot or an untested configuration does not establish compatibility.

## Required flow control

A game can stop reading while the Pico still has data to deliver. Neither side can assume that the other has room for the next message. These rules apply to browsers and every program the game loads, even with hardware handshaking turned off.

* Retain unread and unwritten bytes on a short transfer. Signal busy or keep the request pending when capacity runs out. A pending request must retain its original buffer and exact progress until completion or cancellation.
* Advertise only free receive space. Keep polling at zero credit so opposite-direction traffic and acknowledgements can progress. Retry the same outstanding frame unchanged. Advance the transmit cursor exactly once after a valid acknowledgement. Cache replies for duplicate requests.
* Keep storage bounded. Never block Maple or the network poller waiting for a consumer. A stopped game is subject to the session timeout. Close, disconnect and cancellation must not replay stale data into a new session.
* For TCP streams terminated on the Pico, return receive-window space when bytes move into the reliable Maple reply cache. Only retire outgoing data after lwIP accepts it. For translated TCP, the endpoints own the windows. Direct queues up to eight complete inbound TCP or UDP segments in arrival order, with 4096 bytes reserved for PPP control and worst-case escaping accounted for. Overflow can still cause TCP retransmissions or permanent UDP loss.
* Before promoting a patch, exercise a stalled receiver, short transfers, simultaneous traffic, lost replies, full buffers, hangup and redial. Verify exact bytes and progress after the stall. Hardware acceptance includes sustained play under load and browser return where applicable.

### Reading a FLOW line

Enable debug logging in Advanced or use `--debug-host` with the setup tool. The counters run from power-on. Compare two samples from the same session. A retry or a full buffer by itself doesn't mean data went missing.

| Counter | What it tells you |
|---|---|
| Ring peaks | Most bytes held in each buffer at once |
| `busy`, `zero_credit`, `retries` | Refused uploads, polls with data waiting but no room, and replies sent again from the cache |
| TCP `rx_wait`, `tx_wait` | Polls or callbacks that had to wait |
| Direct `queued`, `peak` | Segments held for later and the longest queue |
| Direct `overflow`, `fail` | Packets turned away and errors while emptying the queue |
| Direct `flushed`, `serial_full` | Packets left when the session closed and failed attempts to write serial data |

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

A running Direct PPP call tests LCP Echo-Reply support starting 1.5 seconds after link-up. Three unanswered discovery requests disable this check for that call. Once a peer has replied, 15 seconds without console serial input triggers an echo. Three consecutive 10-second misses after Maple consumes the probes cause carrier loss and allow redial. A blocked receive queue pauses probing. Any console serial input resets the idle timeout. Empty Maple polls and inbound Internet packets do not. This check leaves raw dial routes and Ethernet sessions alone.

PPP_WATCH reports console idle time, echo support and outstanding work. Look for LCP_ECHO_OK, LCP_ECHO_UNPROVEN or LCP_ECHO_LOST in the debug log. Clients that continue answering PPP after leaving a game still require an explicit hangup or loss of Maple polling.

Debug events distinguish MAPLE_CLOSE, MODEM_HANGUP, MAPLE_REOPEN and MAPLE_TIMEOUT. PPP_DOWN reports the network lifecycle separately.

## Limits and porting

At 60 successful polls per second the payload ceiling is 11,520 bytes per second in each direction. This is an upper bound. The additional transaction can delay DMA completion for other peripherals. Actual timing, frame cost and behavior under heavy VMU traffic have not been measured.

The reserved memory still has references from stock modem code. Its reuse depends on the original physical modem paths remaining inactive. Recheck all addresses, ownership, callbacks, cache handling and list capacity for another game or revision. Another adapter implementation would also need to match the wire protocol, retry handling, pin mapping and response timing.

## Ethernet extensions

Version 3 selects virtual Ethernet at OPEN and stays fixed through CLOSE. DATA carries a stream of big-endian 16-bit lengths followed by 14 to 1514 Ethernet bytes without FCS. Lengths and frames can span polls. Sequence, credit, duplicate suppression and the 192-byte limit still apply. A final incomplete record is discarded on close. The Pico serves DHCP and gateway ARP on this link only. The guest uses 10.77.0.2/24 with 10.77.0.1 as gateway and DNS proxy.

With timing enabled and a debug destination configured, a version 1 OPEN reply can advertise 0x54 in byte 10. The UT modem resident can then send version 2 DATA with a four-byte big-endian timing sample after the padded payload when at most 188 bytes are in use. The three 10-bit fields from low to high are TX, RX and pump. Zero means absent, otherwise subtract one and multiply by 163.84 microseconds. A field of 1023 may be saturated. The reply remains version 1.

The debug server receives LATENCY_US roughly every two seconds. Triples are sample count, mean and maximum in microseconds. Poll measures intervals between newly accepted DATA requests. UDP out measures final upload to local UDP send completion, excluding ambiguous PPP batches. UDP in measures receipt at the Pico to selection of the last byte for a Maple response. Neither measures server RTT. The modem additionally samples pump intervals, first buffered game TX to Maple submission and consumed Maple response to first game RX acceptance. Missed counts dropped poll records since startup. Skipped and clipped counts cover the reporting interval.

Modem reports can include `rx_limit=192` or `rx_limit=224` and `serial=polls/full_tx/full_rx/split/limited/peak`. Each accepted DATA exchange counts once, even if its reply is replayed. A full upload from the console contains 192 data bytes. The optional timing trailer does not count. A full download uses the indicated receive limit. A split means bytes remained queued at the Pico after a full reply. Limited means bytes remained when the console granted less than the receive limit, including zero. Peak is the largest remaining queue in bytes. Counters reset after reporting or on a new session.

Frequent splits suggest testing a wider transfer. Frequent limited replies point to the game draining its receive queue too slowly. A full reply alone can be an exact fit. These measurements use existing polls and include serial traffic before PPP opens.

Run `python tools/serial_stats.py path/to/logfile.log` on the debug server log. The summary separates sessions and gaps in the debug message sequence. A gap can mean lost telemetry or a restart. It does not prove a missed Maple poll. The reported poll interval is the weighted mean of the firmware's rounded window averages.

### Experimental modem replies for 4×4 Evolution

Version 6 keeps the version 1 layout with a larger maximum receive credit of 224 bytes. The upload limit stays at 192 bytes. OPEN and CLOSE carry no data or credit. The adapter treats version 6 as serial and echoes the version in every reply. The test client tries up to three version 6 OPEN requests. Without a valid reply, it increments the session ID and uses version 1. Once open, it keeps the selected version through retries and CLOSE. Redial starts a fresh negotiation.

Only the optional WinCE test build requests version 6. Its reply area starts 6,144 bytes into an 8,192-byte DMA allocation. A full reply uses 236 bytes. Existing game requests and the normal poll cadence are unchanged.

### Wide Ethernet and lobby telemetry

Version 4 uses the same Ethernet record format and stop-and-wait sequencing as version 3. Both endpoints select 4 at OPEN. Bytes 9 and 10 are a big-endian payload byte count (0 through 512) on requests and replies. OPEN and CLOSE carry zero bytes. Each DATA request grants 512 bytes of receive credit through a dedicated 544-byte DMA buffer. The resident consumes the previous reply before advancing the sequence. The Pico retains unsent data and replays cached responses on duplicate requests. A full request needs 133 words of Maple list space including the descriptor. The firmware still accepts older formats. Deploy the new firmware before using the new broadband resident.

LOBBY_US records correlate eight-byte UDP requests to the first reply on the same guest port and remote address/port within five seconds. Status 1 identifies the exact GameSpy `\status\` request. Other eight-byte candidates have status 0. This is a timing heuristic. An unanswered request or missing next poll may produce no record. No packet contents are logged.

- v identifies the transport version. bytes counts reply UDP payload, wire counts bytes added to the downstream ring and chunks counts accepted Maple DATA responses carrying those bytes.
- upload measures from acceptance of the last matched upload to the Pico UDP send call (na if unmatched).
- net measures from that call until the return UDP callback. It includes Wi-Fi and server time.
- wait ends when the Pico selects the last reply byte for Maple. next runs from selection until the next accepted DATA request, including DMA, game-side processing and polling delay.
- total is net + wait + next in microseconds. It excludes upload, pre-submission game time and subsequent game processing. Compare against the displayed lobby ping separately.

### Route reporting for Outtrigger US

An optional 12-byte Ethernet OPEN uses byte 11 = 8 with zero sequence and payload. The Pico samples the selected route when it opens that BBA session. It replies with 8 for DCNet or 4 for local routing and caches the reply for retries. Both use v4 DATA and CLOSE. Ordinary v4 OPEN still gets 4 on either route. After 12 unanswered polls the Outtrigger driver starts a fresh v4 OPEN with a new session ID and the stock retry count.

On US v1.003 the caller at 0x0c111426 passes three attempts. Only the Discover state at 0x0c128388 reads the pointer at 0x0c128470. The patch points that load at a resident word set to six on a matching DCNet OPEN reply and three otherwise. The 3000 ms interval, Offer handling, DHCP Request and lease renewal stay in the game. Changing routes between sessions requires a new OPEN.

### Broadband transmit diagnostics

The TX4 builds for Unreal Tournament, Quake III and Bomberman Online use v4 OPEN, CLOSE and replies. DATA requests use marker 5 with the same 16-bit byte count and a 16-byte trailer following the padded payload. Old firmware will reject these requests. The Pico removes the trailer before Ethernet reassembly. The four big-endian words stay fixed across retries. They contain TX submission ticks, busy wait ticks, RX dispatch ticks and a packed queue snapshot (depth in bits 31–24, paired upload flag in bit 23, partial final record in bit 22, extra records beyond two in bits 21–20, bit 19 reserved, first waiting frame length in 18–8, rejected driver sends in 7–0). The source clock is the game's descending TMU0. The firmware uses UT's scale of 1.28 microseconds per tick. Check the timer configuration before comparing absolute values across games. Zero duration samples are omitted. Rejections are measured modulo 256 per snapshot.

UT_DC_US summarizes accepted requests about every two seconds. The three time fields give sample count/mean/maximum in microseconds. submit measures acceptance by the patched transmit driver to first inclusion in the Maple list. busy times the first frame queued behind a pinned TX until the driver accepts that waiting frame. It cannot time later frames in a deeper backlog. rx measures entry into reply processing to the last complete Ethernet frame's handoff to the stock driver in that transaction. It excludes the time for DMA itself.

tx_polls counts nonempty uploads, including continuations. queued_polls counts samples with a nonempty stock queue. depth_max is the peak number waiting, excluding the active frame. fit counts nonempty uploads with room for the entire next queued frame and its two-byte length. TX4 packs up to four Ethernet records into one 512-byte upload. It never waits for more data or starts another poll. A single frame stays in the stock buffer. Before asking the stock driver to release a descriptor, TX4 copies its bytes into the existing staging area. The last descriptor stays pinned. A record can continue on the next poll. Retries reuse exactly the same bytes.

paired counts uploads containing at least two records. batch gives three counts separated by slashes, in order of three-record uploads, four-record uploads and uploads ending in a partial record. The last count can overlap either of the first two. A partial second record counts toward paired but does not qualify for fit. Counts include accepted transactions once across retries. rejects counts refusals by the patched send callback, not packet loss or stock queue overflow.

### Comparing broadband runs

Use one log per run, or select a single game with the optional time limits. Use the same server and map. Compare lobby and gameplay separately.

```sh
python tools/bba_stats.py baseline.log trial.log
python tools/bba_stats.py trial.log --start 2026-01-01T14:30 --until 2026-01-01T14:35
```

The summary weights window means by sample count. It cannot recover individual packet percentiles from the log. Compare the game's own ping separately. A combined upload saves bus space but may still need another poll to complete its last frame.

SERVICE_US reports the longest observed service time in microseconds for each part of the adapter loop. net includes network callbacks. dc_net is the subset measured while a DCNow connection was present, so it can include unrelated work. vpn includes link checks, game handles game traffic, dc runs the DCNow scheduler, aux covers background services, log sends diagnostics and panel updates the screen. slow counts phases lasting at least one millisecond. These maxima can occur in different iterations.

Run `python3 tests/test_ut_dma.py` from the repository root on Linux with GCC. This feeds the actual list builder into the adapter transaction handler with simulated registers and a synthetic game queue. It tests both byte orders at batch limits one through four. Extra polls measure the wait from the first eligible poll to acceptance of the last byte of a frame. The duplex cases generate independent traffic in each direction. The pressure cases drop acknowledgements and periodically withhold list space or skip a completion. They stress recovery and do not predict ordinary loss rates.

### Identifying the patch under test

The server fingerprints the immutable GET3 offer. The Pico independently hashes the selected .m2w file from byte zero through its declared length, excluding transfer padding. Both use SHA-256 of the complete file, including the label. The short build ID is the first 12 hex digits. A disc ID identifies the game image and the catalog revision identifies the whitelist. Neither identifies a package build.

Use `--package-dir PATH` with `--patches` to switch only the server's package directory. This replaces the package search folder for that process. The pairing key, whitelist and OTA directory stay the same. It does not copy or modify any package. Treat executable packages as trusted software.

The server logs `stage=offered` on the initial request. With reporting firmware, `PATCH_BUILD` includes the source (server, sd or flash), build, disc prefix, stage, session and label. Standalone debug servers can read these reports without serving patches. `last_offer` compares the reported hash with the last offer for a matching disc prefix when available. A mismatch can indicate an override or cached build.

| Stage | Evidence |
| --- | --- |
| preview | The loader requested the first page. A user can still opt out. Single-page packages cannot be distinguished from previews. |
| transfer | The Pico supplied all pages of a multi-page package in sequence. Delivery and successful application are not guaranteed. |
| session | A new Maple network session is active after the transfer. Use this for test correlation. It does not confirm individual hooks or server login. |
| idle | The associated session ended. A redial can start a new session using the same package. |

The Pico repeats the snapshot approximately every ten seconds in existing debug datagrams. A fresh loader ticket resets it. No additional gameplay polls are required. The feature covers developer packages, not built-in fallback patches or games booted normally. An unavailable digest is reported as unknown. Earlier firmware supports only the server-side offer log.

## Developer Ethernet session

The [dcload-ip trial](game/dcload/README.md) uses DC01 on port D with the LD01 request layout. A 24-byte reply starts with 05 e0 c0 81, DC01, the echoed ticket and index. The last eight bytes are the game and selected workstation IPv4 addresses in network order. Index 2 requests the LAN address for a new standalone boot. The workstation address remains zero until the first well-formed dc-tool-ip 2.x VERS datagram from the same subnet. Only that address can then communicate over the upload session. Index 3 refreshes the connection and index 1 closes it. While the disc polls, the Pico refreshes a five-second watchdog indefinitely. Loss of the normal LAN address, DCNet selection or a stopped disc ends availability. The upload protocol has no authentication. Use a trusted LAN.

Standalone dcload requests 1012 bytes at version 11 OPEN and uses the adapter grant. Older version 9 developer OPEN requests retain version 4 framing with a 512-byte cap. Both require an active standalone disc request. Only DATA with zero outgoing bytes grants receive credit. A retransmission must repeat the original request including its version. Only the selected LAN peer can exchange UDP with the game on port 53535. Other sessions keep their ordinary credit and routing rules.

## Negotiated bulk transfers

Version 10 selects application Ethernet. Version 11 selects restricted dcload Ethernet. Both keep the same version throughout a session. Use a new nonzero 16-bit session ID and sequence zero at OPEN. Operations use the v4 header with bytes 9 and 10 forming a big-endian 16-bit field. All operations share the sequence and duplicate-reply cache.

| Op | Request | Response |
| ---: | --- | --- |
| 1 OPEN | Requested bytes, no payload | Granted bytes, no payload |
| 2 DATA | Outbound byte count and payload | Inbound byte count and payload |
| 3 CLOSE | Zero, no payload | Zero, no payload |
| 4 RESIZE | Requested bytes, no payload | Granted bytes, no payload |
| 5 ECHO | Version 10 only, payload byte count and bytes | Identical payload, or four big-endian bytes of the Pico microsecond timer for an empty request |

OPEN and RESIZE accept zero for the default or 128 through 1012 bytes in multiples of four. Protocol 10 uses 512 for zero and accepts the full range. The saved dcload limit applies to protocol 11 only. See the [native SDK](sdk/README.md). A resize takes effect on acknowledgment without flushing queued bytes. If an ACK is lost, retry the exact same frame. DATA and ECHO can carry unaligned lengths up to the grant. Exclude final padding from the byte count. ECHO bypasses both Ethernet queues. Timer differences use unsigned subtraction.

A maximum frame uses all 255 Maple parameter words. Reserve 1024 bytes for the response and another 1024 bytes plus two DMA descriptor words for transmission. See [the application guide](game/dcload/BULK.md) and [tests/test_bulk.c](tests/test_bulk.c).

## Boot loader

The [LD01 protocol and signed loader descriptor](LOADER.md#wire-format) let a bootstrap request a cached stage 2 before the catalog or game is opened. Keep this protocol available to previously burned discs.

## Loader and route diagnostics

LD01 page zero contains the 192-byte descriptor. Each subsequent page carries 192 compressed payload bytes with padding in the final page. The automatic game bootstrap reads only the descriptor via LD01, then uses LD02 pages with 1012 data bytes. Neither operation opens an Ethernet session or changes the driver selected by a game.

Before jumping, the dcload bootstrap sends a best-effort 16-byte Maple request with command LP01 for a verified Pico image or LB01 for the bundled image. The command is followed by the nonzero release number and ticket 0x4d325731, both big-endian. The reply uses LD01 framing with the requested command, echoed ticket and release, and zero padding. Boot does not depend on receiving this reply. An LD01 header read clears the prior selection.

GAME_STATUS records the latest reported handoff and current route on change and periodically in debug packets. The loader fields describe the bootstrap selection, independent of PATCH_BUILD. They do not attest to execution. DIRECT and VPN follow the OLED lobby policy. DCNET requires a live DCNet tunnel. RAW is a separate transparent dial connection. IDLE means no live connection. DC_START and DC_READY are DCNow events.
