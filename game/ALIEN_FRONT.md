# Alien Front Online v1.000 (USA)

**Experimental.** The DTR update passed a byte-for-byte patch decode. Disc rebuild and simulated traffic tests covered the earlier version. A console reached the lobby and briefly listed a created game with the earlier firmware. The AFO-specific openMenu loader subsequently reached an online match on hardware. Hosting, voice and the shared hook remain unconfirmed.

The separate [Live MMU 01 openMenu build](live/README.md) got online through the Pico on two hardware boots, including one with the physical modem removed. It uses the stock disc. The DCP instructions below are for the patched-disc build.

1. Apply [AlienFrontOnline-Maple.dcp](../patches/AlienFrontOnline-Maple.dcp) using the [patching guide](../patches/README.md). The tested source is the original five-track US GDI.
2. [Configure the adapter](../README.md) with the current firmware. The direct file is still called `PRIVATE-QuakeIII-Direct.uf2`. Older Quake-only builds lack the AFO redirect.
3. For manual setup, set one router rule for **UDP 7980 external to UDP 7980 internal**. Reserve the destination address so the rule keeps working. See the [Dreamcast Live port list](https://dreamcastlive.net/connection-guide/).

| Mode | LAN target |
| --- | --- |
| Direct Wi-Fi | The Pico 2 W's Wi-Fi IPv4 address. Use the large address on the OLED. [Static mode](../DIRECT.md#lan-setup) can reuse a free DreamPi address. With DHCP + UPnP, skip manual setup and check the OLED during login. The private PPP address 10.77.0.2 is behind the Pico. |
| DreamPi bridge | The Dreamcast's LAN-side PPP address assigned by DreamPi with proxy ARP. Check DreamPi's log for the Dreamcast IP. Keep DreamPi's AFO TCP redirect active. |

4. Use controller A and adapter D. Select **Online**. Use a normal length dial number such as `1111111`. If the game returns to the menu, check the ISP profile using PlanetWeb or 4x4 Evolution. See [Dreamcast Live troubleshooting](https://dreamcastlive.net/troubleshooting/).
5. Check modem detection, PPP, login, joining and hosting with another player, voice, disconnect and a second dial separately. A lobby connection alone cannot verify the inbound port. Double NAT or carrier-grade NAT can prevent inbound play.

## Direct firmware behaviour

The game retains its original server address. For TCP to 63.251.242.131 on port 8080 the Pico translates both addresses and the client port, preserves the server port and reverses the translation on replies. The default destination is 146.185.135.179 from [DreamPi's AFO address feed](https://dreamcast.online/afo.txt). This is a snapshot. If it changes, run `python3 configure.py direct --afo-server ADDRESS` with the new IPv4 address and reflash. On Windows use `py` instead of `python3`.

The lobby returns a gameplay address and port. These use [ordinary TCP and UDP forwarding](../DIRECT.md#limits). The first valid outbound SYN to the legacy lobby also reserves UDP 7980, allowing previously unseen peers to send to the console. Hangup clears the socket and translation state. No inbound TCP rule is needed. Keep the DreamPi listener on the LAN and do not use a DMZ.

## Rebuilding and verification

Use the [developer tools](README.md) and run the following from the repository root.

```sh
python3 game/build.py --game afo input/disc.gdi --out build/afo
```

The builder also accepts an extracted stock `1ST_READ.BIN`. It checks the 2,307,169-byte executable's SHA-256 and the edit preimages. The verified GDI build changed six sectors at LBAs 547873, 548841, 548894, 548993, 548994 and 548995. All five tracks and the inventory of 273 files were compared.

| Artifact | SHA-256 |
| --- | --- |
| Original executable | `d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b` |
| Patched executable | `be02b6a1f88f96c1dfed2cfa3e0c714e948bdb0648255f8829d2b0e4ef48965f` |
| DCP | `056f1ede5d21a31f637e70b4683ed5a7bf033cb6ada655dc5a510dd2d836e704` |

The US build uses addresses based at 0x0C010000. At file offset 0x10C the probe mask changes from 15 to 8 to select the internal modem path. The DTE factory at 0x0C1F4240 loads replacement Open, Close and SetEvent pointers from 0x0C1F4344 through 0x0C1F434C. The automatic Maple list finalizer call at 0x0C20EB04 uses the literal at 0x0C20EB64. The Maple context pointer is at 0x0CCC998C and the timer routine at 0x0C20B5FC. The driver uses the uncached P2 alias for DMA reads. The reused region 0x0C2406B8 through 0x0C24164B matches the stock modem data displaced by the Quake III driver. Stock physical modem routines still reference this space, so the patch depends on those routines remaining inactive.
