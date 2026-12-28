# Private PPP VPN diagnostic

This optional Pico 2 W build uses the OpenVPN client and packet filter from DC-PicoLink revision 1977271. They are MIT licensed, copyright 2026 blaskkaffe and DC-PicoLink contributors. Keep the upstream license with any permitted binary distribution. The profiles have separate usage considerations. Get permission from the operator before use. Never publish the profiles, build tree or configured firmware.

## Building

Use Pico SDK 2.3.1 with submodules including mbed TLS 3.6.6. Set PICO_SDK_PATH as described in BUILD.md. Point DC_PICOLINK at the external checkout, PATCH_DIR at the generated loader headers and PRIVATE_BUILD at a fresh directory outside both repositories. The default build has no VPN dependency.

```bash
umask 077
cmake -S firmware -B "${PRIVATE_BUILD:?}" -DPICO_BOARD=pico2_w -DMAPLE_DIRECT=ON \
  -DM2W_BBA=ON -DM2W_TIMING=ON -DM2W_PATCH_DIR="${PATCH_DIR:?}" -DM2W_VPN_ROOT="${DC_PICOLINK:?}"
cmake --build "$PRIVATE_BUILD" -j6
```

Use the Direct setup command in BUILD.md with `--template "$PRIVATE_BUILD/maple_net.uf2"`. Keep the configured file private.

The generated vpn_profiles.h and firmware embed plaintext client credentials. Use a private build directory even when working from a copy of the source. Restrict access to the device too.

## Behavior

The adapter starts the VPN at LAN startup and sends the active interface MAC as IV_HWADDR. It tries server.list in order, then remaining profiles. A failed session closes PPP and waits 15 seconds before trying the next profile. A PPP hangup leaves the VPN available for redial. Power off or switch firmware to end this behavior.

The client follows the supplied profile trust model with the supplied CA, TLS authentication and server certificate purpose. As with the upstream embedded implementation, it does not check certificate dates or match a DNS hostname. The dedicated TLS settings are specific to this client.

PPP assigns tunnel IP plus one to the console and plus two to the Pico peer. The VPN carries traffic for its subnet and pushed IPv4 routes. Public traffic retains Direct NAT. The adapter recognizes the Power Smash TCP lobby at 172.17.18.2 port 9500 and forwards it to 146.185.135.179 on the same port. It filters repeat SYNs from source ports 3200 through 3205 within one second to the same destination. The diagnostic has a fixed lobby rule and no general DreamPi rule updater. It rejects redirect-gateway, drops fragmented inner packets, and leaves BBA and raw Sega Rally traffic on Direct.

## Testing

Run `bash tests/test_vpn.sh` with PICO_SDK_PATH and M2W_VPN_ROOT exported. The Linux test needs GCC, CMake, Python 3, OpenSSL, OpenVPN 2.6 or newer, iproute2, TUN and user/network namespaces. It generates temporary certificates and uses an isolated loopback server. It exercises PPP addressing, a pushed route, a tunneled UDP echo, lobby NAT in both directions, duplicate SYN handling and carrier loss. The test uses a simulated physical interface. Physical hardware, operator authorization, live server behavior and long-term reconnect stability need separate verification.
