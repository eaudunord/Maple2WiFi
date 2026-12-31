# Choose how many bytes to send over Maple

For dcload-ip, open **Advanced > Maple bulk transfers**. Start with 1,012 bytes. If you change the number, the page estimates the rate at 60 transfers per second. An actual upload also depends on how often the Dreamcast asks for data and how quickly the PC sends it.

![A 1,012-byte transfer gives an estimated 59.3 KiB per second at 60 Hz](../../docs/images/transfers.png)

## Request a size from your own program

For a new KallistiOS game, start with the [SDK](../../sdk/README.md). If your program already controls the Maple queue, include [m2w_bulk.h](../../sdk/include/m2w_bulk.h). The dcload header includes the same code. Your program controls the polling rate.

1. Keep `m2w_link` in static storage or on the heap. Its request buffer takes 255 words.
2. Supply a function that makes one exchange on port D, unit 0, command `0x80`. Pass the request words to the Maple controller in host order without changing them.
3. Return the entire response in host order, including the header, or `NULL` on timeout. Keep the buffer valid until the next call. See `bulk-test.c` for a working example.

```c
#include "m2w_bulk.h"

static m2w_link adapter;
static uint8_t rx[M2W_TRANSFER_MAX];

// poll_bus is supplied by the application. Use a fresh nonzero session ID.
int example(m2w_bus_fn poll_bus, void *context, unsigned session) {
    int grant = m2w_open(&adapter, poll_bus, context, session, M2W_TRANSFER_DEFAULT);
    if (grant < 0) return -1;

    grant = m2w_set_transfer_size(&adapter, 768);
    if (grant < 0) return -1;
    // Always use the actual grant, even when the request was smaller.
    unsigned limit = m2w_get_transfer_size(&adapter);
    int n = m2w_exchange(&adapter, NULL, 0, rx, sizeof rx);
    if (n < 0 || (unsigned)n > limit) return -1;
    // Feed rx[0..n) into the application's Ethernet stream parser.
    return m2w_close(&adapter);
}
```

A loaded application opens its own version 10 session. The bootloader closes its restricted version 11 session before handing over. Only one session can own the link at once. Serialize all calls, including resizes. OPEN and SET return the selected number of bytes. dcload passthrough requests 1012 bytes at OPEN and respects the granted size. The factory default for apps requesting zero is 512, the original maximum is 1012 and the smallest setting is 128. Use increments of four. Zero requests 512 for apps. The saved dcload limit applies only to version 11 sessions.

Allocate the full 1024-byte DMA response even if you normally request fewer bytes. A 1012-byte payload plus the two protocol words and Maple header fills that space. The callback must manage DMA ownership, alignment and cache coherence. Applications using KOS should schedule through its Maple queue and keep the controller and VMU slots available.

DATA returns the number of received bytes or -1. A successful call acknowledges all supplied transmit bytes. A zero-byte transmit is a receive poll. Pass at least the granted size as receive capacity. Each Ethernet record is a two-byte big-endian length followed by the frame. Split and concatenate records across transactions as necessary. Retain unsent bytes and partial records across size changes. A local argument failure sends nothing. An exhausted retry budget clears the grant. Reopen with a fresh ID after a transport failure.

## Testing

Build and upload the standalone bulk-test.bin with the regular developer command. The test uses the driver's application API and operation 5, with no data forwarded to the LAN. The Pico's receive timer measures elapsed time between samples. Each row reports successful comparisons out of 60, retry count and approximate bytes per second per direction. The count includes retries for the resize and timer samples. Watch for a size-dependent rise in retries. A failed negotiation, bad transfer or close fails the test.

For native testing from the repository root, use a C11 compiler.

```sh
cc -std=c11 -O2 -Ifirmware tests/test_bulk.c -o test_bulk
./test_bulk
```

The test connects the firmware and application through a simulated Maple bus. It checks every allowed size and the four possible padding lengths. It also checks policy, partial records, bad responses, duplicate control requests, dropped acknowledgments, sequence wrap, failure recovery, legacy sessions and developer-mode credit. The packet-count comparison assumes a continuously full receive queue. Hardware throughput depends on bus scheduling, other peripherals and the network.

Run tests/test_direct.sh for the broader network checks. Storage and recovery tests use tests/test_ota.sh with the signed test feed. The browser test uses tests/test_stock_page.js and the reviewed reference UF2.
