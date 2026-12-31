# Check your Maple2WiFi settings

Try one change at a time. After **Save and restart**, reopen setup and check that the change stuck. Back up your card and keep a copy of the supplied firmware. A full flash erase can remove the key the Pico needs to read its backups.

## First boot

If you've installed the release firmware, start at step 2.

1. Disconnect the adapter from the Dreamcast. Hold **BOOTSEL** through the pinhole on the back of cluoma's prebuilt adapter while connecting USB and copy `Maple2WiFi.uf2` to the drive. When the drive disappears, disconnect USB. With the console off, insert your FAT32 card and plug the adapter into port D.
2. Stay at the console menu. On a familiar network, hold the front button for three seconds and release. Open the address on the display. At a new location, hold for ten seconds instead, join the temporary Wi-Fi network and open **http://192.168.4.1/**. Enter the PIN. Use a trusted network because setup uses HTTP.
3. To add Wi-Fi, pick an empty profile and choose **Search for networks**. Pick a 2.4 GHz network or type a hidden name. Choose **Next**, enter the password and choose **Finish**. This tests the connection and saves both pages. Watch the display for the result and reconnect to your home network.

## Test a LAN patch

Open the project directory. Substitute the PC's LAN address. Use Python 3.10+. The server remembers its identity in your user profile.

```powershell
python -m pip install cryptography
python patch_http.py --bind 192.168.0.21
```

The tool exports the packages at startup. Restart it after changing files. Use a fresh site directory when removing packages so old objects cannot remain available. Use `--site` for a separate output folder or `--packages` for other .m2w files. Allow the local device to reach TCP 8080.

1. In **Advanced > Patch sources and updates**, choose **Add source**. Enter the printed base URL and select **Check source**. Review the address and description, leave **Game patches** selected, confirm trust and choose **Add source**. Put the LAN source at priority 1. Save and restart.
2. Start a game you have on the server, such as Quake III. Temporarily disable **SD card** so you can tell where the patch came from. Check the source on the TV. On the PC, look for a successful `GET` of `patches/<disc SHA-256>.bin`. The patch log should say `source=http`. The Pico has 4.45 seconds to check all sources together, so a slow first source can leave little time for the rest.
3. To collect logs too, stop the first server. Run the commands below with your PC address after `--bind` and the adapter address after `--pico`. Enter the PC address in **Debug logging**.

```powershell
python patch_http.py --export-only
python debug_server.py --bind 192.168.0.21 --pico 192.168.0.42 --http-site build/local-source
```

## Updates and trust

- **Manual check.** On your home network, check for firmware or game loader updates. Expect a result for each enabled source with permission to supply that item. For a loader, check whether it needs newer firmware.
- **Install.** Choose **Apply** and leave power on. If the firmware needs a loader, the offer lists both. Wait for confirmation and restart, then reopen setup and compare the versions. **Install from SD** uses the signed `M2W/LOADER.BIN`.
- **Automatic check.** This starts off. When enabled, the Pico checks the selected sources in order while idle before launch and again after six hours. It stops at a valid current release. Required loaders come with firmware. Separate loader upgrades need your approval.
- **Source order.** You can configure up to eight online sources including GitHub. Move GitHub down or disable it to test a different publisher.

![The update page shows the installed firmware, stored loader and last loader used](docs/images/updates.png)

The bundled local example serves patches only. A firmware or loader check there needs the corresponding signed release files. A missing object can produce a failed check. The official channel on main pins firmware, loader and all 36 patches to the signed release tag.

Use HTTP only on the Pico's local subnet. HTTPS requires a public host, clock synchronization and a certificate chain trusted by this build. Use a direct base URL ending in a slash. Redirects must stay within the source transport policy. Only trust patch authors whose code you would run on your console. New sources start with patch permission only when patches are available. Grant loader and firmware permissions explicitly. See [source setup and publishing](RELEASE-POLICY.md).

The Pico looks up patches by full disc digest. Keep the [audit records](PATCH-SOURCES.md) and resident hook ranges with your release.

Official updates use device.txt with firmware/<sha256>.bin and loader/loader.idx with loader/<sha256>.lz4. A local mirror can host those unchanged. The official source uses a signed channel to choose the release tag. Custom mirrors serve all files directly under their own base URL. Publishers can set the loader requirement with `loader_feed.py --min-firmware N`.

## Other hardware checks

- Set the dcload-ip limit between 128 and 1012 bytes in increments of four. The displayed rate estimates 60 transactions per second. Loader downloads retain 1012 bytes. Applications negotiate independently.
- Enable SD logging without UDP logging. Check M2W/DEBUG.LOG and DEBUG.OLD. The default 16384 KB budget is split equally. Writes are buffered, so the final events can be lost on power-off.
- Enable Dreamcast Now to edit the username and email. Enable dual boot to show the vendor upload controls. The approved Pico2Maple-W UF2 is supplied separately.
- Save first, reopen setup and back up to M2W/SETTINGS.BIN. The encrypted backup restores to this Pico only. Change a setting, restart with another card and confirm the change persists. Power off before swapping cards. Restore the original backup explicitly and check the display.
## What does factory reset remove?

Only try this if you want to start over. Type `RESET` to confirm. It clears internal profiles, service data, preferences, cached patches and the independently downloaded game loader. Required loaders installed with a firmware bank stay with that bank. The device key, firmware, installed vendor image and SD files stay intact. The card can stay inserted. Keep power connected throughout flash writes.
