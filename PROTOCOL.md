# Maple transport

The patched game submits a request at the end of its normal Maple DMA list. The adapter responds only to the custom command on port D. Core 1 handles the two-wire Maple link using PIO. Core 0 runs Wi-Fi and either the raw TCP bridge or a local lwIP PPPoS peer. The network loop and bus loop communicate through two 16 KiB rings.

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

One request may be outstanding. The game advances its transmit queue only after a matching acknowledgment. A missing response causes a retry. The adapter caches the most recent reply so a lost reply does not duplicate outbound bytes. Exchange can carry data in both directions. Only the indicated byte count is delivered. Open and close use zero data bytes and zero credit. Only byte-identical retries receive the cached reply. Close discards unread inbound bytes so the adapter can finish draining outbound traffic. A repeated close can still receive its final acknowledgment. A new open after timeout or link loss creates a fresh session even if the console reuses the previous ID. An idle timeout of ten seconds releases the network session.

## Quake III integration

The US executable loads at 0x8C010000. Subtract the base to obtain a file offset.

| Address | Purpose |
| --- | --- |
| 0x8C052794 and 0x8C052798 | Select the modem path |
| 0x8C127740, 0x8C127744, 0x8C127748 | Redirect DTE Open, Close and SetEvent |
| 0x8C128CB0 | Replace the automatic list finalizer called at 0x8C128C50 |
| 0x8C14FD00–0x8C150C93 | Replacement driver and state within the previously used modem region |

Open saves the two stock transfer callbacks and installs the timer pump through 0x8C1323E0. The timer respects callback byte counts and retains partial transfers in 512-byte queues. Close removes the timer, pumps once and requests asynchronous drain. A stopped polling loop or immediate reopen can lose final bytes. SetEvent returns success as in the tested serial implementation.

The stock code checks for idle DMA, takes its lock, builds the list, sets MDSTAR and starts DMA. The hook reads the context pointer at 0x8C53B168. The last descriptor and word count are at offsets 0xFCC and 0xFD8. The two list bases and active index are at 0x10A8, 0x10AC and 0x10B8. If there is enough room, the hook appends a port D descriptor and moves the end flag. Otherwise it leaves the existing list terminated. The reply buffer is 32-byte aligned and accessed uncached. No separate DMA transfer or interrupt chain is installed.

## Limits and porting

At 60 successful polls per second the payload ceiling is 11,520 bytes per second in each direction. This is an upper bound. The additional transaction can delay DMA completion for other peripherals. Actual timing, frame cost and behavior under heavy VMU traffic have not been measured.

The reserved memory still has references from stock modem code. Its reuse depends on the original physical modem paths remaining inactive. Recheck all addresses, ownership, callbacks, cache handling and list capacity for another game or revision. Another adapter implementation would also need to match the wire protocol, retry handling, pin mapping and response timing.
