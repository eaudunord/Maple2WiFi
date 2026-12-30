# Maple2WiFi 0.9.0-beta.2 | Hardware beta

Use a Pico2Maple **Pico 2 W** in controller port D and a controller in port A. Keep your old firmware and back up both cards before testing. The adapter card and the GDEMU card are separate. This package includes no games.

Public Beta 5 users need a one-time USB upgrade. Its updater cannot read the coordinated firmware and loader channel.

## First launch

1. With the console off, put the **M2W** folder on the root of the adapter's FAT32 microSD card. Merge it with your existing folder and keep a backup of any modified patches. The folder includes 36 game packages and an optional signed Loader 5 for older boot media. See **GAMES.md** for disc revisions.
2. Disconnect the adapter from the Dreamcast. Hold BOOTSEL while connecting USB to the PC. Copy **Maple2WiFi.uf2** to the boot drive. When it disappears, disconnect USB. Insert the adapter and turn on the console.
3. Join the temporary network on the display, open http://192.168.4.1/ and enter the displayed PIN. On a configured unit, hold the front button for three seconds and release to open setup on your LAN. Holding it for ten seconds starts the temporary access point without erasing settings.
4. **Upgrading from an SD configuration?** Choose **Advanced > Backup and restore > Import old SD settings** with the original card inserted. Wait for the restart. Settings now live on the Pico. Otherwise select **Search for networks**, choose your network, then **Next** and **Finish** after entering the password.
5. For a reproducible SD test, disable online patch sources under **Advanced** and save. Leave automatic firmware updates off during this beta. The embedded game loader works without installing an update.

## Choose a launch method

- **GDEMU and openMenu**. Use the [Maple2WiFi Card Manager](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle/blob/main/MAPLE2WIFI.md). Back up its tools/openMenu/M2W.BIN and replace it with the one in this kit. Enable Maple2WiFi and regenerate your own menu. Highlight the game and press X in Folders view or B in other views. Choose **Launch with Maple2WiFi**. Release the buttons.
- **Original drive, experimental**. Burn Maple2WiFi-Game.cdi as a CD-R image. Boot it and wait for the swap prompt and the drive to stop before inserting your original game disc. Physical swapping still needs verification.

Expect the Maple2WiFi splash and Loader 5. Check the title and patch source. Press A or Start to confirm the selection. Down selects Boot normally. Right from there selects More info. Up returns to Launch with patch. Start with normal routing and automatic IP and DNS. For a first test, Quake III Arena US v0.800 uses E2972C01.M2W.

## Optional tests

- The new boot images bundle Loader 5. With an equal or older stored version the screen should report the bundled loader. On older media install M2W/LOADER.BIN from Advanced after updating firmware. Hold B during startup to force the bundled copy if a newer loader is installed.
- Check **Log to SD card** and save. Reproduce the problem and wait several seconds before powering off. Look in M2W/DEBUG.LOG and DEBUG.OLD. Remove personal information and network addresses before sharing excerpts.
- To try an HTTP source, open the **Server** folder and follow **Server/SETTINGS-TEST.md** starting with the LAN patch section. The server creates a local identity automatically. Enter the URL, choose Check source and confirm the permissions. For GitHub testing enable eaudunord GitHub at priority 1. The official channel follows main. SD card has its own enable switch and priority.

## Timing check

Sega Marine Fishing US v1.001 is a browser-only test. Its stock boot executable has a possible Maple wait loop. Compare controller response when entering and leaving the browser, then reconnect. This is a static finding. A gameplay regression has not been established.

## Feedback

Report the exact game region and revision, loader number, launch method, route, patch label, what worked and where it stopped. Test a return to the menu and a second connection when possible. Include any display message. Keep passwords, keys, settings backups and unredacted logs private.

This is an experimental build. The full game list has not been retested on hardware with these boot images. Unknown memory ranges in the inventory need further review. Source snapshots, credits, licenses and file checksums are included.
