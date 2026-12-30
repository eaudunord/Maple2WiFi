# Maple2WiFi settings test, build 5

Use the Pico 2 W USB installer in the test kit. Keep your previous UF2 and a copy of your adapter card. Preserve the existing device key by avoiding a full flash erase. Use the existing Maple2WiFi game loader. This test needs no replacement disc.

## First boot

1. With the Dreamcast disconnected, hold BOOTSEL while connecting USB and copy Maple2WiFi.uf2 to the boot drive. Disconnect USB after the drive disappears. With the console off, insert the adapter and any FAT32 card you want to use.
2. Power on and stay offline at the menu. Hold the **front button** for three seconds and release to open LAN setup. At a new location hold for ten seconds to start the temporary access point. Join the network shown on the display, open http://192.168.4.1/ and enter the displayed PIN. Use a trusted network because setup uses HTTP.
3. The Pico reads its internal settings on every boot. **If your settings were on SD**, open **Advanced > Backup and restore > Import old SD settings** with your original card present. This explicitly copies the old CONFIG.INI, network profiles and service settings, including VPN profiles. The original importer can mask plaintext credentials on that card. Set up any old paired patch server again as an HTTP source.
4. For a new network choose an empty profile, **Search for networks**, select a 2.4 GHz network, **Next**, enter the password and **Finish**. You can cancel the wizard or enter a hidden network name. Finish tests the connection before saving both pages. Watch the display for the result. Reconnect to the home network for update checks.

## Test a LAN patch

Run these commands in the extracted kit or project directory. Substitute the PC's LAN address. Use Python 3.10+ and keep the generated private key in your profile.

```powershell
python -m pip install cryptography
python patch_http.py --init-key --bind 192.168.0.21
```

Omit `--init-key` on subsequent runs. The tool exports the packages at startup. Restart it after changing files. Use a fresh site directory when removing packages so old objects cannot remain available. Use `--site` for a separate output folder or `--packages` for other .m2w files. Allow the local device to reach TCP 8080.

1. In **Advanced > Patch sources and updates**, choose **Add source**. Enter a name, the printed base URL and **only the printed public key**. Put the LAN source at priority 1. Save and restart.
2. For an unambiguous test, launch a matching game such as Quake III without its SD patch. Look for a successful GET of `patches/<disc SHA-256>.bin` and the patch report with `source=http`. The menu shares a 4.45 second lookup window across enabled sources. A slow or unavailable source can time out. SD packages remain the final fallback.
3. To run the same file source and UDP logging together, stop the standalone HTTP process. Export once and start the debug server, replacing both IP addresses. Set the debug destination to the PC. The combined server restricts HTTP and UDP to the selected Pico.

```powershell
python patch_http.py --export-only
python debug_server.py --bind 192.168.0.21 --pico 192.168.0.42 --http-site build/local-source
```

## Updates and trust

Up to eight sources include the fixed eaudunord GitHub entry. You can disable or reorder it. Automatic firmware updates default to off. The Pico checks opted-in sources in order when idle before a game launch and periodically after six hours. A valid current release ends the automatic check. Manual checks on the home LAN list results for every enabled source. Select Apply for the desired release. Loader updates are manual and display any firmware requirement. Install from SD reads a signed M2W/LOADER.BIN. Restart after a successful online loader installation.

The bundled local example serves patches only. A firmware or loader check there needs the corresponding signed release files. A missing object can produce a failed check. The official channel on main pins firmware, loader and all 36 patches to the signed release tag. Earlier builds need one USB upgrade.

Use HTTP only on the Pico's local subnet. HTTPS requires a public host, clock synchronization and a certificate chain trusted by this build. Use a direct base URL ending in a slash. The Pico does not follow redirects. Only trust patch authors whose code you would run on your console. A blank patch key selects the pinned official key. Custom keys cannot authorize firmware or loader changes.

The static site exposes index.json for readers. The Pico looks up a file directly by the full disc digest. The first 64 bytes are an ECDSA P-256 signature over the unmodified .m2w file using SHA-256, with r and s each encoded as 32 big-endian bytes. The remaining bytes are that file. The public key is a 65-byte uncompressed point in hex. Keep your detailed patch audit and hook ranges alongside the exported site. The transfer index alone does not document resident memory usage.

Official updates use device.txt with firmware/<sha256>.bin and loader/loader.idx with loader/<sha256>.lz4. A local mirror can host those unchanged. The official source uses the signed M2W2 channel to choose the release tag. Custom mirrors serve all files directly under their own base URL. Publishers can set the loader requirement with `loader_feed.py --min-firmware N`.

## Other hardware checks

- Set the dcload-ip limit between 128 and 1012 bytes in increments of four. The displayed rate estimates 60 transactions per second. Loader downloads retain 1012 bytes. Applications negotiate independently.
- Enable SD logging without UDP logging. Check M2W/DEBUG.LOG and DEBUG.OLD. The default 16384 KB budget is split equally. Writes are buffered, so the final events can be lost on power-off.
- Enable Dreamcast Now to edit the username and email. Enable dual boot to show the vendor upload controls. The approved Pico2Maple-W UF2 is supplied separately.
- Save first, reopen setup and back up to M2W/SETTINGS.BIN. The encrypted backup restores to this Pico only. Change a setting, restart with another card and confirm the change persists. Power off before swapping cards. Restore the original backup explicitly and check the display.
- Factory reset requires typing RESET. It clears internal profiles, service data, preferences, cached patches and the downloaded game loader. The device key, firmware, installed vendor image and SD files stay intact. The card can stay inserted. Keep power connected throughout flash writes.
