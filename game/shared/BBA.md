# Official Dreamcast BBA feasibility

Static investigation by ChatGPT 6.3 Astra. No runtime or hardware validation yet. The initial target is ChuChu Rocket US MK-51049 V1.007. Addresses below assume the 0x8c010000 mapping. Each executable replaces the other.

## Where to intercept

| Observation | Gameplay | DreamKey |
|---|---|---|
| Executable CRC32 | 83e2ca42 | ceec9661 |
| Strip 14 bytes for transmission | 8c065cde | 8c0dcc62 |
| Call into PPP transmit | 8c065cf0 | 8c0dcc74 |
| SH-4 literal holding transmit target | 8c065db0 | 8c0dcd34 |
| Transmit entry | 8c066a84 | 8c0f8250 |
| Receive protocol comparison against 0x21 | 8c066f38 | 8c0f86ec |
| Rebuild Ethernet header and deliver | 8c066018 | 8c0dcf9c |
| Receive callback slot | 8c27a6b8 | 8c359ff4 |

The transmit wrapper copies the frame after the 14-byte header, stores a pointer at descriptor offset 0 and a 16-bit length at offset 4, and calls through a literal. Its caller-side path does not propagate the transmit result. A driver must establish buffer lifetime, backpressure and retry behavior before returning. The entry checks connection state and selects PPP IPv4 or compressed TCP protocols. Intercepting before compression avoids having to decode those protocols on Ethernet.

On receive, the 0x21 case checks state before calling the header builder. The builder requests at least 64 bytes through a callback, copies two fixed six-byte addresses, sets EtherType 0x0800, copies the IP data and calls the same callback again. The same placeholder addresses occur in both executables. Keep the game's synthetic headers private. Use the BBA's real MAC and the resolved next-hop MAC on the wire. Confirm ownership, required headroom, padding and thread context in a live trace before injecting packets.

The 26-byte transmit sequence around the strip and call matches in both executables. The receive dispatch, header construction and protocol selection each have unique matching instruction sequences in both. These signatures did not match US Alien Front Online CRC32 0198974f. This is evidence for one shared implementation, not a universal signature. Require the linked checks and resolved branch targets together. The literal addresses are audit landmarks, not a patch table.

## Proposed test order

1. In Flycast with BBA emulation, trace an ordinary dial, first DNS request and reply, socket traffic, disconnect and redial. Confirm these callbacks are on the live path, identify who owns each buffer and trace which connected-state changes are required. Record the maximum time between service opportunities. Test the browser independently.
2. Validate GAPS detection, nonblocking link startup, receive ring wrap and a local ARP exchange in isolation. Poll with a bounded budget. Avoid replacing game interrupt handlers or monopolizing G2 during audio and GD-ROM activity. Stop the NIC before executable reload. Check that the game does not independently claim the BBA.
3. Keep dial and PPP control on the Pico for the first integration. Configure IPCP to give the game a unique BBA LAN address and reachable DNS. Keep the Pico on a different address. Divert IPv4 in both directions before PPP framing. Implement ARP, gateway selection, receive filtering and MTU checks on the Dreamcast. Test LAN UDP first, then DNS, game TCP and reconnect. Check whether the existing service redirects need to move with the traffic.
4. Trace and locally reproduce the library's link-up, addressing, DNS, hangup and reopen events. Only then remove the Pico from the dial path. The current loader still requests overlays on each executable transition. A truly boot-only Pico would require retaining both overlays or another patch source across reloads.

## Size and compatibility

The installed wire sizes are 2452 and 3304 bytes. Gameplay has 3980 bytes including state, with only 16 bytes left after the current linked BSS. DreamKey has 3584 bytes of code space and 1536 bytes of state space. Replacing the Maple transport could reclaim memory. Adding another complete driver alongside it would require more space. Measure linked code, stack and live data separately.

The installed DreamSDK dcload-ip rtl8139.o measures 1865 bytes of text and 48 of data. It references external packet storage, helpers and packet processing. This is a size reference only. The KOS implementation uses a 16 KiB receive ring in adapter memory and a separate large host queue. Prototype a polled driver using adapter memory and the game's existing packet storage before reserving permanent RAM.

Driver references are [KallistiOS](https://github.com/KallistiOS/KallistiOS/blob/master/kernel/arch/dreamcast/hardware/network/broadband_adapter.c) and [dcload-ip](https://github.com/KallistiOS/dcload-ip/blob/master/target-src/dcload/rtl8139.c).
