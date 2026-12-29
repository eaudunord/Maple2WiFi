# Optional VPN setup

Most games use your normal internet connection. **Power Smash** needs access to a private game network. If you don't play a game that needs a VPN, skip this page.

There is only one [Maple2WiFi firmware](firmware/Maple2WiFi.uf2). Adding or removing VPN settings does not require reinstalling it.

## Add profiles

Ask the game network operator for permission and compatible profiles. The download contains no accounts or VPN credentials. Keep the profiles on your own computer.

1. Follow [Prepare your computer](SERVER.md#prepare-your-computer) to create a pairing key and install the setup tools.
2. Create a folder called `profiles` beside `setup_server.py`. Put the operator's `server.list` and `.conf` files in it. Use the files as supplied.
3. Follow [Pair the adapter](SERVER.md#pair-the-adapter) and add `--vpn profiles` to the command for your storage method. For example, a cardless setup with wireless updates enabled uses the following command. Replace the example address with your computer's home network address.

```sh
python setup_pico.py --pair paired-patches/patch.key --patch-host 192.0.2.20 --ota --vpn profiles
```

4. After the adapter reconnects, wait for **READY** before dialing. If the screen says **VPN CONNECTING** or **VPN DNS**, give it time to finish.

With profiles installed, the adapter connects automatically. Under normal routing, modem games using PPP wait for the VPN. The adapter checks each destination against the VPN subnet and routes supplied by the server, including any game address redirects. Other destinations go directly over your home network. Broadband games and Sega Rally 2's separate connection use the normal connection. [DCNet](SD-CONFIG.md#dcnet-for-modem-and-broadband-games) bypasses VPN routing.

In a game such as Ooga Booga, you can switch lobbies without hanging up. The OLED follows the most recent eligible outbound game traffic. **VPN** means the adapter sent it through the tunnel. **DIRECT** means it went through the home network. DNS lookups and late TCP acknowledgements do not switch the label. If both routes are busy, the display can alternate.

If the screen keeps showing **VPN RETRY**, check your network and ask the operator whether the profiles are still valid. To return to ordinary networking without a card, repeat the pairing command without `--vpn profiles`. For a card configured with VPN profiles, power off and set `vpn_profiles=0` in `M2W/CONFIG.INI` on that card. Keep your pairing key.

The client is designed for compatible game networks. It does not provide a general privacy VPN. See [client credits and limitations](CREDITS.md).
