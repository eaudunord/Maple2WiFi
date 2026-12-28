# Pico2Maple network profiles

Dual-Direct and Dual-VPN are the baseline for new installations. They always start Maple2WiFi until you opt in to [dual boot](DUAL-BOOT.md). Legacy SD-Direct and SD-VPN builds remain available for matching OTA layouts. All four support browser setup with or without a microSD card. The installer contains no personal credentials. Keep provisioned cards, flash dumps, pairing files and private logs private.

## Separate LAN addresses

The SD and dual-boot networking builds use two addresses on the same Ethernet or Wi-Fi MAC. This applies even without a card. The larger OLED address is the Pico's DHCP lease for setup, debug, patch checks, VPN transport and OTA. The idle DC line shows the game address. Point the PC server's `--pico` filter at the large address. Wi-Fi and USB Ethernet can receive different leases.

- Keep game forwards such as UDP 7980 on the Dreamcast address. Both DHCP options choose the local .98 for games. A saved static address now selects the Dreamcast address. The active DHCP lease supplies the LAN mask and router. The Pico probes for conflicts before enabling games. Keep the DreamPi offline while the adapter claims the same address.
- Exclude .98 from the DHCP pool. Remove any old .98 DHCP reservation on the adapter MAC. If you want a predictable management IP, reserve a different free address for the Pico. A conflicting lease stops networking. Correct the reservation and power cycle. A custom game address must also be outside the pool and on the same subnet.
- Direct PPP and virtual Ethernet use the game address. For VPN PPP the console keeps its tunnel IP and direct connections use the game address on the LAN. Game TCP and UDP ports are preserved, including unsolicited arrivals during a session. The game address cannot access the Pico setup listener. Raw Sega Rally TCP accepts replies only on its dialed connection. UPnP asks the router to forward UDP 7980 to the game address. Some routers only accept mappings to the requesting IP. Use a manual rule in that case.
- Prefer specific port forwards. The board still processes incoming frames and the game receives unfiltered TCP and UDP while online. Address separation provides no physical isolation. Never forward the management address. Older non-SD templates and PRIVATE images still use a shared address. Avoid exposing them during migration or rollback.

## Browser setup

Use the matching installer in step 3 of the PC setup section. An existing working SD configuration is imported as the active profile. No game or OpenMenu update is needed.

| Situation | Adapter behavior |
| --- | --- |
| First boot with a supported USB Ethernet link | Requests DHCP and displays the HTTP address and code. Falls back to the Wi-Fi access point if no lease arrives within 12 seconds. |
| First boot without a wired link | Starts a temporary WPA2 access point and displays its SSID, key, HTTP address and code. |
| Hold the front button for 3 seconds and release before 10 | Opens setup at the current LAN IP. If the network is unavailable the adapter tries the access point. |
| Hold the front button for 10 seconds | Ignores the active network temporarily and repeats first-boot discovery. Saved profiles stay intact. With a cable attached choose **Start setup Wi-Fi** on the LAN page to enter new Wi-Fi credentials. |
| First recognized Maple2WiFi request | Closes setup, discards pending trials, restores the normal interface and locks the button until reboot. A completed Save already in progress finishes and reboots. |

The yellow front switch uses GP8, physical pin 11. The SD firmware configures it as an input with a pull-up and recognizes a press when the switch connects it to ground. For a switch wired to 3.3 V, build with `-DM2W_SWITCH_ACTIVE_HIGH=ON`. Release the switch after power-on before starting a hold. BOOTSEL remains available for USB flashing. Sampling stops after the loader contacts the Pico. Ordinary controller polls leave setup available. Allow an OTA trial or active update to finish first. If the switch is inaccessible, a one-line `M2W/SETUP.TXT` containing `AP` or `LAN` on a FAT32 card requests setup once.

### Connecting from a browser

1. Hold the yellow button for three seconds while idle. Open the HTTP address on the OLED. If using the temporary setup network, join M2W-XXXX with the OLED KEY and visit http://192.168.4.1/. Stay connected if your device reports no internet.
2. Both pages open read-only. The active network name, addresses and service settings are visible locally. Passwords and pairing keys are never returned. Enter the four-digit OLED PIN and choose **Log in**. Setup closes after five failed attempts, five minutes or loader contact. Refreshing discards the browser draft and requires login again. After login, choose **Exit without saving** on either page to close setup without restarting. Confirm to discard edits on both pages. This leaves any already installed Pico2Maple firmware in place.
3. In **LAN Settings**, choose a profile. Switching slots loads that slot's network fields. Select an empty slot to add a network. Leave the password blank to retain it for the same SSID. Ethernet takes priority when connected. A wired-only profile has no SSID.
4. In **Dreamcast Settings**, set DNS and select DHCP, static IP or DHCP with UPnP. Choose a free static address outside the router DHCP pool and different from the Pico lease. The adapter uses the current mask and gateway.
5. In **Advanced**, set logging and patch server IPv4 addresses, the AFO redirect, pairing and OTA. A blank pairing field retains the existing key. A new key takes 64 hexadecimal digits. OTA requires paired patch service. VPN files stay provisioned separately. The dual builds also offer optional [Pico2Maple switching](DUAL-BOOT.md).
6. Use **Save and restart** from either page to apply both. New Wi-Fi credentials are tested when using Wi-Fi. The setup AP closes during the test. Static mode checks address conflicts and gateway reachability before saving. Watch the OLED for **SETTINGS SAVED** and an automatic restart. A failed network check leaves the saved profile unchanged. A silent host may still own an address.

Use a trusted network. HTTP is unencrypted. Anyone observing this traffic could read the PIN, session token and any new credentials. Use the temporary WPA2 setup network when appropriate. Do not expose the management address to the internet.

### Dreamcast Now

Reporting starts **off** on both new and upgraded installations. Open **Advanced > Dreamcast Now**, sign in with the OLED PIN, enable sharing and choose **Save and restart**. The setting applies to all four network profiles. To stop reporting, uncheck sharing and save. An existing online entry can remain visible until the service expires it.

- Leave the name blank to skip profile setup. For first-time setup, enter a public name of up to 32 ASCII letters, digits, spaces, dots, underscores or hyphens. The optional Gravatar email is trimmed, lowercased and converted to an MD5 hash on the Pico. Use setup on a trusted network because the browser sends the form over local HTTP. A blank email keeps the saved hash. The forget option removes it locally.
- After a successful heartbeat the adapter checks the profile at most once per boot if a name is supplied. It only submits a recognized blank username form, preserving any existing nonempty email hash. The profile service uses HTTP, including the name and email hash. Edit an existing profile on DCNow itself. Changing between Wi-Fi and USB Ethernet can select another profile because they have different MAC addresses.
- During an active PPP or emulated BBA connection, the adapter syncs time with time.google.com and posts to dcnow-2016.appspot.com over verified HTTPS. Updates use the SHA-256 hash of the active adapter MAC in uppercase colon notation. They include the SHA-256 hash of the latest eligible console UDP port 53 A query when available. This includes console queries routed through the VPN. The Pico sends presence through its own LAN connection. Names, game and online status may be public. Hashes are identifiers and do not guarantee anonymity.
- Updates wait at least 15 seconds after completion. Shared gameloft and onsen0.overworks.isao.net lookups go out once per session. Appspot and Pico lookups are excluded. Games using numeric addresses may show online without a title. Failed requests back off from 30 seconds to five minutes.
- With debugging enabled, look for DC_START, DC_CLOCK on first time sync, DCNOW, optional DC_PROFILE and DC_STOP. DCNOW bytes=74 indicates a query hash and bytes=0 an empty heartbeat or failed attempt. The rc field is the HTTP status, with zero for no status. A 2xx heartbeat confirms API acceptance. The public website can still fail independently.

Optional CONFIG.INI keys are dcnow=1, dcnow_name and dcnow_email_hash (32 lowercase hex digits). Omit the keys for defaults. Never put a raw email address on the card. The card stores the public name and hash in CONFIG.INI. Cardless setup stores them in the encrypted service record. Older firmware may reject these keys or skip the new service record. Clear the name and hash and disable sharing before downgrading.

### Storage and precedence

- The firmware selects one set of four profiles at boot. A configured FAT32 card takes priority. A blank card with existing flash settings leaves flash active. With no previous settings the firmware saves to a mounted card if available, otherwise to Pico flash. The browser identifies the destination. There is no automatic copying between media.
- Each slot holds network name, password, address mode, IP address, mask, gateway and DNS. The selected slot boots until changed. Recovery via Ethernet can save a wired-only slot. Its SD configuration includes `wired_only=1`. Remove that line if manually supplying Wi-Fi credentials.
- Flash-only operation stores authenticated encrypted profile records in alternating 4 KiB sectors at physical offsets `0x213000` and `0x214000`. SD uses `M2W/NET0.BIN` and `M2W/NET1.BIN` alongside the active CONFIG.INI and SAFE files. Active INI edits take priority. A browser save rewrites the INI with masked credentials and replaces comments and formatting.
- Pairing, service permissions and VPN files remain separate from the four network slots. The active card supplies them when configured. Otherwise the firmware uses encrypted onboard settings. The web interface preserves them when switching profiles. Browser-only setup defaults to no pairing, patch service, debugging, OTA or VPN profiles.
- An invalid configuration on a mounted card stops startup. Back up the whole M2W folder before recovery. CONFIG.NEW and CONFIG.BAK are reserved for interrupted writes. FAT updates across multiple files are not atomic. Power off before changing cards.

## Moving a configured adapter to cardless operation

1. Install the matching updated firmware with the working card in place. For OTA, let the trial boot finish before migration. Keep a backup of the card and the server pairing key.
2. Power down and put a plain ASCII file named `M2W/COPY.TXT` on the Pico card. Its only line should be `COPY`. This explicitly replaces the Pico's onboard network slots and services with the card's settings. Leave this file off cards used for temporary overrides.
3. Boot with the card inserted. Wait for **COPY VERIFIED**. The marker is removed on success. **COPY FAILED** means keep the card installed and check the files. A failed or interrupted migration may have updated one of the two stores. Correct the problem and retry before removing the card.
4. Power down before removing the card. On the next boot look for **PICO SETTINGS**. Check patch downloads, debug and VPN with the same server and network. A configured card inserted at a later boot still overrides the onboard settings.
5. With the PC patch server running, launch the games you want cached through the package-aware loader. Wait for `PATCH_SAVED` for the main catalog or `PACKAGE_SAVED` for a game package in an enabled debug log. Then stop the server and cold boot without the card. A cached game package should still appear after the server timeout. The card copy operation migrates settings only. Loose SD packages must be published by the paired server to enter the onboard cache.

## Pairing without a card

Use the browser to configure a network. Return to the temporary AP with the ten-second hold. If Ethernet is attached, choose **Start setup Wi-Fi** on the wired setup page. Use the yellow front button after boot. Connect a trusted PC to the temporary network with the OLED KEY. Keep the Pico card removed.

Install the Python `cryptography` package on the PC before joining the setup AP. Run the following in the project or diagnostic folder, substituting the local server address and file locations.

```sh
python setup_pico.py --pair paired-patches/patch.key --patch-host 192.0.2.20 --debug-host 192.0.2.20 --ota --vpn profiles
```

The helper prompts for the displayed KEY and PIN, then sends authenticated encrypted blocks to the setup AP only. The service upload is unavailable over normal LAN HTTP. Wait for **SETTINGS SAVED** and automatic restart. Staged means received in RAM only. A dropped connection requires a fresh run. Omit `--vpn`, `--debug-host` or `--ota` to disable those features. Every upload replaces the service set. Network slots remain intact. Use an authorized VPN folder containing server.list and up to eight .conf files. The VPN client requires a VPN build. Keep the same patch.key to reuse cached data.

## Onboard repository

The 4 MiB Pico 2 W layout keeps the existing boot and OTA regions below 0x200000. The following offsets are physical.

| Offset | Allocation | Use |
| --- | ---: | --- |
| 0x200000 | 72 KiB | Two 36 KiB slots for the authenticated 32 KiB catalog and residents |
| 0x212000 | 4 KiB | Device key |
| 0x213000 | 8 KiB | Two generations of four network slots |
| 0x215000 | 200 KiB | Two 100 KiB service banks with pairing, debug, OTA and up to eight encrypted VPN profiles |
| 0x247000 | 1,764 KiB | Rotating cache of 441 sectors for individual packages |

Each 4 KiB package sector carries up to 4,000 bytes of package data. The 32 KiB package limit and the existing catalog limits still apply. A resident package of 3,704 bytes takes one sector. A full-size package takes nine. A new version can temporarily occupy space alongside the previous version. Old entries are recycled when the ring wraps. Cache contents are authenticated with the pairing key, but patch payloads are readable in a raw flash dump. This is a cache, so keep the originals on the PC.

For game packages the Pico checks the paired server, then a matching local card file, then the authenticated flash copy if the server is unavailable. An explicit server miss or a complete response with invalid authentication suppresses the flash fallback for that request. Removing a package from the server does not erase older offline copies. The console still asks before launching a developer package. `PACKAGE_RAM` indicates a live result without guaranteed persistence. `PACKAGE_CACHE` reports a restored package. No package write is required during gameplay.

## PC setup

1. Prepare a FAT32 card. Keep a backup of any existing files and use a trusted PC. Existing packages in M2W can stay. Avoid an existing CONFIG.INI, SAFE0.BIN, SAFE1.BIN, NET0.BIN, NET1.BIN or VPN profile set from another setup.
2. Run `python configure.py sd` in the project or `python setup_sd.py` beside the diagnostic images. Enter the card root. The default is DHCP. The three LAN features are opt-in. The --pair option takes the path of the server's patch.key. The --legacy option reads network defaults from a previously configured paired OTA installer. The --vpn option takes the operator-authorized directory containing server.list and .conf files and requires a pairing key and Python cryptography. It writes encrypted profiles. The firmware contains the VPN client alone.
3. Eject the card, power off and insert it in Pico2Maple. Flash Dual-Direct.uf2 or Dual-VPN.uf2 with BOOTSEL for the initial migration. Disconnect the USB Ethernet dongle while flashing. Never connect PC and console power at the same time. Firmware configured through the old installer uses different OTA authentication settings.
4. Check for SD SETTINGS and network startup. Before treating an import as complete, power down and verify the secret values in M2W/CONFIG.INI have been replaced with @ characters. A failed setup may leave plaintext on the card. Fix the indicated error and retry. Keep the card installed.
5. Subsequent wireless updates require the updated PC server and both patches=1 and ota=1. Use the matching SD firmware for OTA. A first boot on the SD firmware does not need an OpenMenu rebuild if the package-aware menu is already installed.

## Editing CONFIG.INI

Power off. Change only the fields you need and boot again. A run of @ characters means keep the existing saved secret. Replace the **entire** value after the equals sign to change that secret. Do not type quotes. A blank pairing_key disables pairing and requires patches=0, ota=0 and vpn_profiles=0. Configure new VPN files if the pairing key changes. Passwords and SSIDs consisting entirely of @ are reserved.

The following illustrates the layout after import. The example addresses are placeholders. Use UTF-8 without BOM, literal key=value lines, no sections or inline comments. Blank lines and comments starting with # or ; are accepted. Maximum 2,048 bytes. Values are case sensitive. Spaces in a password count.

```ini
ssid=@@@@
password=@@@@@@@@
pairing_key=@@@@@@@@
network=dhcp
address=0.0.0.0
netmask=0.0.0.0
gateway=0.0.0.0
dns=46.101.91.123
afo=146.185.135.179
debug=0
debug_host=192.0.2.10
patches=0
patch_host=192.0.2.20
ota=0
vpn_profiles=0
```

| Setting | Effect |
| --- | --- |
| network | dhcp, static or upnp. For static fill the game address, netmask and gateway. Management always uses DHCP. |
| debug | 1 sends LAN telemetry to debug_host over UDP 47980. Debug traffic can contain private information. |
| patches | 1 checks the paired local PC at patch_host over UDP 47980. The server must accept this Pico's IP and use the same patch.key. This is independent of logging. |
| ota | 1 allows authenticated wireless firmware checks at patch_host. Off by default. |
| vpn_profiles | Count of provisioned encrypted VPN files from 0 through 8. Direct builds ignore them. |

With patches off the device can still use its verified cache, built-in catalog and local M2W packages on the card. No public Internet patch service is contacted. Keep any future official signing trust separate from local developer pairing.

## Recovery and privacy

The firmware checks the INI on boot. It encrypts changed secrets with AES-256-GCM, writes the alternate SAFE file and verifies it before masking the INI. Unchanged boots do not rewrite the settings. The key is generated on the adapter in the reserved physical flash sector at 0x212000, outside the firmware slots. Nonblank unrecognized sectors are never erased automatically. VPN files are separately encrypted using a key derived from the PC pairing key. Settings such as IP addresses and switches remain readable and editable.

If the newest valid file is damaged, an older valid file may restore older credentials. A different adapter or full flash erase requires re-provisioning. Preserve your original credentials and pairing key. If starting over, back up the card and use a fresh card. The firmware never automatically deletes a vault to recover from a key error.

Masking is not secure erasure. Flash wear levelling and previous copies may retain plaintext. Anyone with the adapter and its flash contents may recover the device key. The older personalized installer and inactive firmware slot may still contain old secrets. Treat the PC, adapter and card as private. A new firmware build alone does not sanitize a previously used device.

## Build and tests

Enable M2W_SD_CONFIG, M2W_OTA and MAPLE_DIRECT. Provide M2W_PATCH_DIR containing only catalog.h, cycle_frames.h and patch_frames.h. No private_update.h is needed. For VPN, supply M2W_VPN_ROOT for the client sources. This build omits the generated VPN profile header. Use the existing A/B partition installer layout. Raw application UF2 output is not the first-install image.

The repository harness pipes the synthetic encrypted messages from tests/test_repository.py into tests/test_repository.c using Mbed TLS and a flash model. It covers migration, failed commits, authentication, cache wraparound and recovery. The host test tests/test_sd_settings.c exercises simulated card and flash storage, setup forms, button holds and Mbed TLS. tests/test_setup_session.c injects loader requests during DHCP, AP setup, LAN setup, and address probes. Run the OTA harness with M2W_SD_CONFIG defined on the simulated device and M2W_SD_CONFIG=1 on the test driver for SD OTA coverage. Physical SD writes, interruption during real FAT metadata updates, and network login still need console testing.

References include the [Pico SDK random API](https://www.raspberrypi.com/documentation/pico-sdk/high_level.html#group_pico_rand) and the [Mbed TLS authenticated GCM API](https://mbed-tls.readthedocs.io/projects/api/en/v3.6.3/api/file/gcm_8h/).

## Virtual broadband adapter addressing

In Dreamcast Settings, choose BBA addressing for the selected profile. Existing profiles default to **Respect Dreamcast settings**. The SD option is `bba_force=0` or `bba_force=1`. Use the new firmware before adding this optional key. The Pico keeps its separate DHCP management address.

* **Respect Dreamcast settings** supplies the configured Dreamcast address, LAN mask, router and adapter DNS to DHCP clients. Explicit DNS queries go to the chosen server, including the router. For manual addressing, use an unused address on the same subnet, with the LAN mask and router. Exclude that address from the router DHCP pool. The Pico learns one source through ARP or IPv4 per session and probes the LAN for conflicts before forwarding. Reconnect after changing the in-game settings.
* **Force adapter configuration** keeps the configured game IP on the LAN and translates a different valid in-game address for that session. Ordinary UDP and TCP DNS queries on port 53 use the configured resolver. This cannot change addresses embedded in game payloads or fix a wrong subnet or gateway in the console.
* Point manual forwards at the effective game address, never the management address. The existing UPnP helper only handles AFO UDP 7980. The profile switch does not change PPP. No DHCP requests cross to the router from the virtual BBA.
* Check the debug log for `BBA_ACK` on DHCP, or `BBA_PROBE` then `BBA_READY` on a newly learned LAN address. `BBA_CONFLICT` blocks forwarding, `BBA_INVALID` rejects an unsafe source and `BBA_ALIAS` indicates forced address translation.
