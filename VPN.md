# Optional VPN setup

Most games use your normal internet connection. **Power Smash** needs access to a private game network. If you don't play a game that needs a VPN, skip this page.

The release package already includes the operator's profiles. Wait for **READY** before you dial. If you see **VPN CONNECTING** or **VPN DNS**, give it a moment. [See how to read the connection display](#how-to-tell-which-route-a-game-is-using).

The setup below is for people who build their own firmware or want to supply their own profiles. A saved set takes priority over the built-in set. Removing saved profiles restores the built-in ones if your firmware includes them.

## Add profiles

These steps use a PC and the Maple2WiFi source folder. The profile tool still needs a private file called `patch.key` to protect your profiles. You don't need that file to add a normal patch source in the browser.

**Back up your settings first.** This tool replaces the service settings. It disables any VPN, paired update or debug option you leave out. Make a note of any custom server settings you want to keep.

1. Install Python 3.10 or newer. In the project folder run `python -m pip install cryptography`.
2. If you already have `paired-patches/patch.key`, keep it. Otherwise run `python setup_server.py` once to create it.
3. Make a `profiles` folder beside `setup_pico.py`. Copy the operator's files into it.
4. With power off, remove the adapter card and unplug Ethernet. Power on and hold the front button for ten seconds while offline. Join the temporary Wi-Fi network shown on the adapter.
5. Run the command below. Replace `192.168.1.20` with your PC's usual address on your home network. Enter the **KEY** and **PIN** from the display when prompted.

```sh
python setup_pico.py --pair paired-patches/patch.key --patch-host 192.168.1.20 --vpn profiles
```

Wait for **SETTINGS SAVED** and the restart. Rejoin your home network. Before dialing, wait for **READY**. **VPN CONNECTING** and **VPN DNS** mean setup is still in progress.

## How to tell which route a game is using

With profiles installed, the adapter connects automatically. Under normal routing, modem games using PPP wait for the VPN. The adapter checks each destination against the VPN subnet and routes supplied by the server, including any game address redirects. Other destinations go directly over your home network. Broadband games and Sega Rally 2's separate connection use the normal connection. [DCNet](SD-CONFIG.md#dcnet-for-modem-and-broadband-games) bypasses VPN routing.

In a game such as Ooga Booga, you can switch lobbies without hanging up. The OLED follows the most recent eligible outbound game traffic. **VPN** means the adapter sent it through the tunnel. **DIRECT** means it went through the home network. DNS lookups and late TCP acknowledgements do not switch the label. If both routes are busy, the display can alternate.

If the screen keeps showing **VPN RETRY**, check your network and ask the operator whether the profiles are still valid. To remove these profiles, repeat the upload without `--vpn profiles`. Keep the key. Changing a file on the SD card won't change the active settings on current firmware.

The client is designed for compatible game networks. It does not provide a general privacy VPN. See [client credits and limitations](CREDITS.md).
