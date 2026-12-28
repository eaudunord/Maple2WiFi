# Maple2WiFi

Play supported Dreamcast games online through controller port D. Maple2WiFi runs on a Pico2Maple adapter and works with GDEMU and openMenu. Your game files stay unchanged. The menu applies a small patch each time you launch a game.

**[Download Maple2WiFi.uf2](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/firmware/Maple2WiFi.uf2)** · **[Find your game](patches/packages/README.md)** · **[Get the matching Card Manager](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle/blob/main/MAPLE2WIFI.md)**

This is a community proof of concept. Check the game list for your region and version before you start.

## What you need

- A Dreamcast with GDEMU, a controller in port A and a supported game.
- A Pico2Maple with a **Pico 2 W**, a USB data cable and a computer.
- A 2.4 GHz Wi-Fi network or a [compatible USB Ethernet adapter](SD-CONFIG.md).
- A FAT32 microSD card for the Pico2Maple, or a computer running the [patch server](SERVER.md).

The easiest setup uses two cards. The **GDEMU card** holds your games and menu. The **Pico2Maple card** holds the patches. You can leave your computer off while playing.

## 1. Install the firmware

Back up your adapter saves and GDEMU card first. Maple2WiFi takes over the adapter at startup. You can [enable the original Pico2Maple features separately](DUAL-BOOT.md).

1. Disconnect the adapter from the Dreamcast and unplug any USB Ethernet adapter.
2. Hold **BOOTSEL** on the Pico board while connecting it to your computer with the USB cable. Release BOOTSEL when a new drive appears. The yellow front button is for network setup.
3. Copy [Maple2WiFi.uf2](firmware/Maple2WiFi.uf2) to that drive. Wait for the drive to disappear, then disconnect the cable.
4. With the Dreamcast off, plug the adapter into **port D**. Turn the console on and stay at the menu.

## 2. Connect to your network

1. Join the temporary Wi-Fi network shown on the adapter screen with your phone or computer. Enter the password marked **KEY**. Stay connected if your phone says the network has no internet. If the adapter is already connected by Ethernet, use a device on the same home network.
2. Open the address on the adapter screen in a browser. On the temporary Wi-Fi network, use **http://192.168.4.1/**.
3. Enter the four-digit **PIN** from the screen and choose **Log in**.
4. Under **LAN Settings**, enter your home Wi-Fi name and password. For Ethernet, leave the Wi-Fi name blank. Leave **Dreamcast Settings** at their defaults for your first game.
5. Choose **Save and restart**. Return your phone or computer to your home network.

One firmware download covers all games. Without VPN profiles, games use your regular internet connection. Some games, including Power Smash, need [additional VPN setup](VPN.md).

## 3. Add a game patch

Turn off the console. On the **Pico2Maple microSD card**, create a folder named `M2W`. Download your game’s file from the [game list](patches/packages/README.md), rename it to the SD filename in the table and put it in that folder.

For example, the US version of ChuChu Rocket uses `M2W/A6EB61E0.M2W`. Check that your computer hasn't added a second file extension. Insert the card into the adapter before powering on. You can add several games at once.

## 4. Launch the game

1. Use the [Maple2WiFi version of GD MENU Card Manager](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle/blob/main/MAPLE2WIFI.md). Choose **openMenu**, enable **Maple2WiFi** and regenerate the menu on your **GDEMU card**. Repeat this only when the menu or loader changes.
2. Highlight your game in openMenu. Press **X** in Folders view or **B** in other views. Choose **Launch with Maple2WiFi**.
3. Check the game name and press **A** to run the patch. Press **B** to start normally.
4. Choose the game's online option. For Unreal Tournament and Phantasy Star Online Ver. 2, choose **Broadband**. For the other listed games, use the modem option if asked.

## Need help?

| Problem | What to try |
|---|---|
| Can't open setup | Restart the console and stay in openMenu. Hold the yellow button for three seconds, release it and open the displayed address. |
| Changed Wi-Fi networks | Hold the yellow button for ten seconds before launching a game. This reopens first-time setup and keeps your saved networks. |
| No Maple2WiFi launch option | Check that you used the linked Card Manager and regenerated the GDEMU menu with Maple2WiFi enabled. |
| No matching patch | Check the game region, version and SD filename. A translation or modified image can require its own patch. |
| Can't host a game | See [network settings and port forwarding](SD-CONFIG.md). |

[Wireless updates](OTA.md) · [Patch server](SERVER.md) · [Network settings](SD-CONFIG.md) · [Developer guide](BUILD.md) · [Credits](CREDITS.md)

ChatGPT 6.3 Astra generated most of the code. The project owner directed development and tested on original hardware. Forks, improvements and ports are welcome under the [MIT license](LICENSE).
