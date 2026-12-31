# Adding Wi-Fi to a Dreamcast game

If your game already uses KallistiOS sockets, you can keep the code that talks to your server. The part that changes is how you start networking. Maple2WiFi connects through controller port D, so players can leave the modem or broadband adapter in the expansion slot.

Your game can start on its own. Players don't need a patch or the Maple2WiFi game disc.

This is a preview for firmware **0.9.0-beta.2**. We've tested a simulated adapter in Flycast. We'd especially like to hear how the examples work on a real Dreamcast.

## Try it before changing your game

Start with `probe.bin`. It sends a short message to the adapter and checks that the same message comes back. That answers the first question when something goes wrong. Can the Dreamcast talk to the adapter?

Plug a controller into port A and the adapter into port D. For these tests, use your home network and leave DCNet off. If you have another way to run Dreamcast programs, you can use it. The instructions below use the standalone `dcload-ip.cdi` disc.

1. Boot the disc. Write down the **Dreamcast IP address** on the TV.
2. On your PC, open a DreamSDK or KallistiOS (KOS) shell in the SDK folder. If you have the source code only, run `make` first.
3. Run the command below, replacing `192.168.0.98` with the address on your TV.

```sh
dc-tool-ip -t 192.168.0.98 -n -x probe.bin
```

You should see **Echo OK** four times, then **PASS**. The two columns show how many bytes the program asked to send at once and how many the adapter allowed. Press **Start** to exit.

If the upload worked but the test failed, check port D and the firmware version first. The probe doesn't need a server running on your PC.

## Send something to your PC

Now you'll test the whole trip from the Dreamcast to the PC and back. You'll need two addresses. Here's how to tell them apart.

| Example | Where to find it | Where to use it |
|---|---|---|
| `192.168.0.98` | Dreamcast address on the dcload screen | After `-t` when you send a program |
| `192.168.0.21` | PC's address on your home network | After `SERVER=` and when you start the Python script |

The address you use to open the Pico's settings page is a third address. You won't need it here.

In the SDK folder, run both commands with **your PC's address**. The first builds the examples with that address. The second starts a small test server. Leave that window open.

```sh
make SERVER=192.168.0.21
python examples/server.py 192.168.0.21
```

Boot back into dcload. Open a second shell in the SDK folder and send the UDP example to **the Dreamcast**.

```sh
dc-tool-ip -t 192.168.0.98 -n -x udp.bin
```

Look for **10 / 10** and **PASS**. Each message is 1,400 bytes, so it takes several trips through the controller port. Partway through, the program switches from 1,012 bytes per transfer to 512 and back again. The messages should still arrive intact.

Return to dcload once more and try the HTTP example.

```sh
dc-tool-ip -t 192.168.0.98 -n -x http.bin
```

This asks the PC for `/test` over TCP. **PASS** means the PC replied with the expected text. Stop the Python server with **Ctrl+C** when you're done.

### If the probe passes but the other tests fail

- **Waiting for DHCP** means the Dreamcast is waiting for a network address. Check that the Pico has joined your network.
- **The Dreamcast has an address, but the PC shows no requests.** Compare the address after "Connecting to" on the TV with the address the Python script printed. If they differ, rebuild with the correct PC address and upload the new program.
- **The addresses match.** Check whether your PC allows the Python server to receive TCP and UDP on port 4242 on your private network. Some guest Wi-Fi networks keep devices from talking to each other.

## Add it to a KOS project

Build the library with the same toolchain you use for your game. Add `-Ipath/to/sdk/include` to your compiler flags and put `path/to/sdk/build/libmaple2wifi.a` after your game's object files when linking. You can also compile [m2w_kos.c](kos/m2w_kos.c) as C11 directly in your project.

If you already use `INIT_NET`, remove it for this build. The driver needs to register the adapter before KOS starts networking. It won't take over if another network driver has already registered.

```c
#include <kos.h>
#include <stdio.h>
#include "m2w_kos.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

int main(void) {
    netif_t *net = m2w_kos_init(1012);
    if (!net) {
        puts("Couldn't connect. Check the adapter in port D.");
        return 1;
    }

    printf("Dreamcast IP: %u.%u.%u.%u\n", net->ip_addr[0],
           net->ip_addr[1], net->ip_addr[2], net->ip_addr[3]);

    // Open your IPv4 sockets here.
    // Close them and stop your network threads before shutdown.
    m2w_kos_shutdown();
    return 0;
}
```

Call `m2w_kos_init` once when the player chooses to go online. Getting an address can take a while. If you want the menu to keep responding, run this in a separate thread. Leave Maple, interrupts and threading enabled.

After that, use your usual `AF_INET` sockets. [udp.c](examples/udp.c) sends and checks a series of messages. [http.c](examples/http.c) shows how to handle a reply that arrives in pieces. Both use [common.h](examples/common.h) to connect.

When the player goes offline, call `m2w_kos_shutdown()` once. It calls `net_shutdown()` for you. If the adapter stops responding and the driver gives up retrying, close your sockets, shut down the driver and start it again.

## How much data should I send at once?

Start with 1,012 bytes. That's the most the adapter can transfer in one go. Use 0 to ask for the default of 512, or choose any multiple of four from 128 to 1,012. The dcload setting in the web page only affects uploads through dcload.

KOS usually checks the adapter once per video frame. The driver can hold 8 KiB of outgoing data. If you send a lot of UDP messages at once, you can fill that space before the adapter has time to catch up. Spread them over several frames. If a message matters, have the other end confirm it arrived.

## KOS function reference

| Function | What to expect |
|---|---|
| `m2w_kos_probe(bytes)` | Before starting networking, check that the adapter answers. Returns the transfer size or -1 on failure. |
| `m2w_kos_init(bytes)` | Start networking and get an address. Returns a pointer to the KOS network interface or `NULL`. |
| `m2w_kos_grant()` | Read the current transfer size. Zero means the driver is inactive. |
| `m2w_kos_request_size(bytes)` | Returns 0 if the request was queued or -1 on error. The driver uses the most recent request on its next poll. Check the size again afterward. |
| `m2w_kos_flush(timeout_ms)` | Wait for the Pico to accept the outgoing data. Returns 0 on success or -1 on failure. The remote player may still be waiting for it. |
| `m2w_kos_shutdown()` | Wait up to half a second for queued data, then stop networking and close the adapter connection. |

If you're working directly with the driver, a full queue can return `NETIF_TX_AGAIN` for a nonblocking send. Some KOS IPv4 functions don't pass that error back to your game.

## Writing your own network driver

You can skip this section if you're using the KOS driver.

[maple2wifi.h](include/maple2wifi.h) handles Ethernet frames in C11. Your engine schedules Maple requests and manages DMA buffers and cache coherence. Use port D, unit 0, command `0x80`. The [bus callback](include/m2w_bulk.h) returns an aligned 1,024-byte response buffer in host word order, or `NULL` on timeout.

1. Keep `m2w_eth` in static or heap storage. Call `m2w_eth_open` with a fresh nonzero 16-bit session ID. It returns the transfer size. Use MAC address `02:4d:32:57:00:02` and request an address with DHCP.
2. Call `m2w_eth_send` with one Ethernet frame, 14 to 1,514 bytes excluding the trailing checksum. Zero means queued. Retry the same frame later on `M2W_BUSY`. Invalid lengths return -1. Only one caller may send at a time.
3. Keep calling `m2w_eth_poll` from one thread, even when you have nothing to send. It returns the number of stream bytes received, including the length fields. A negative result means you need a new session. Copy or process each incoming frame before the receive callback returns.
4. Call `m2w_set_transfer_size` or `m2w_close` on `&eth.link` between polls on that same thread. Before closing, stop new sends and keep polling until `head` equals `tail` if you need to finish sending queued data.

Applications use protocol 10. Standalone dcload uses protocol 11. This SDK supports IPv4 and leaves Pico settings alone.

## What we've tested

The host tests cover all 222 transfer sizes. Flycast obtained an address and completed ten UDP round trips with a simulated adapter. We also tested the Python server locally. We still need to check the physical controller port, speed on a real network and the Dreamcast HTTP example.

In the full repository, `make fixture` in the SDK folder builds a separate UDP test with a simulated adapter. The three examples above use the real adapter.
