# Maple2WiFi

Maple2WiFi lets you play supported Dreamcast games online through controller port D. Plug in a Pico2Maple adapter, connect it to your Wi-Fi and pick a game. You can leave your modem or broadband adapter where it is.

**[Check whether your game is supported](patches/packages/README.md)** before you start. The list covers 33 games. Some have more than one release, so check the region and version too. The [hardware notes](patches/packages/README.md#hardware-observations-and-open-issues) cover what people have tried on a real Dreamcast.

## What's in the release package?

Extract the whole ZIP before you start. You'll use the firmware and one of the two ways to start your game.

| File or folder | What it's for |
|---|---|
| `Maple2WiFi.uf2` | Firmware for the adapter, including the game network VPN profiles. |
| `Maple2WiFi-Game.cdi` | A boot disc for a Dreamcast with its original disc drive. |
| `CardManager` | A Windows app for setting up a GDEMU card. It includes openMenu with the Maple2WiFi loader. |
| `M2W` | All 36 game patches, ready to copy to the adapter's microSD card. |

The loader applies the patch in memory when you launch the game. Your original files stay as they are.

## What you'll need

- A Dreamcast, a controller in port A and a supported game.
- A [Pico2Maple adapter](https://github.com/cluoma/Pico2Maple-fw) with a **Pico 2 W**, a USB data cable and a computer.
- A 2.4 GHz Wi-Fi network or a [compatible USB Ethernet adapter](SD-CONFIG.md).

For the **original disc drive**, you'll need a CD-R and software that can burn CDI images. Disc swapping still needs testing on real consoles. For details about the adapter or to download its original firmware, visit [cluoma's Pico2Maple project](https://github.com/cluoma/Pico2Maple-fw).

## 1. Install the firmware

Back up your saves and any cards you use with the Dreamcast. The adapter will start in Maple2WiFi mode after installation. You can [set it up to run the original Pico2Maple software too](DUAL-BOOT.md).

1. Unplug the adapter from the Dreamcast. Disconnect any USB Ethernet adapter.
2. On cluoma's prebuilt adapter, press and hold **BOOTSEL** through the **pinhole on the back** while connecting the USB cable to your computer. On a bare Pico 2 W, use the BOOTSEL button on the board. Release it when a drive appears. The front button is for setup later.
3. Copy `Maple2WiFi.uf2` from the release package to that drive. Wait for the drive to disappear, then unplug the cable.
4. With the console off, plug the adapter into **port D**. Turn on the Dreamcast and stay at the menu.

## 2. Connect to your network

The adapter creates a temporary Wi-Fi network so you can tell it how to join your home network.

1. On your phone or computer, join the network shown on the adapter. Use the password marked **KEY**. If your phone warns that there's no internet, stay connected.
2. Open **http://192.168.4.1/** in a browser. Enter the four-digit **PIN** on the adapter and choose **Log in**.
3. Choose **Search for networks**, select your home Wi-Fi and choose **Next**. Enter your home Wi-Fi password.
4. Choose **Finish**. The adapter tests the connection and saves your settings. Reconnect your phone or computer to your home network.

![Select your Wi-Fi network or type its name, then choose Next](docs/images/networks.png)

The screenshots use example networks and game details. Your adapter will show what's available at your location.

**Using Ethernet?** Open the address on the adapter screen from a device on the same network. Enter the PIN, then choose **Save and restart**. You can skip the Wi-Fi steps.

## 3. Get the patch for your game

For a first try, leave **eaudunord GitHub** enabled. The adapter downloads a matching patch when you launch a game. You don't need to leave your PC running.

To keep the patches on the adapter, turn off the console and copy the entire `M2W` folder to the top level of a FAT32 microSD card. This card goes in the **Pico2Maple**. Your GDEMU card holds the games and menu.

To try the card first, turn the console back on and stay at the menu. Hold the **front button** for three seconds and release it. Open the address on the display and log in. Under **Advanced > Patch sources and updates**, enable **SD card**, give it priority **1** and choose **Save and restart**.

You can also copy just one patch. For example, the US release of ChuChu Rocket uses `M2W/A6EB61E0.M2W`. Use the filename in the [game list](patches/packages/README.md) and check that your computer hasn't added a second extension. To use only the card, enable **SD card** in **Advanced**, disable the online sources and save.

## 4. Launch the game

### GDEMU and openMenu

1. Back up the GDEMU card and connect it to your Windows PC. Open `CardManager/GDMENUCardManager.exe` from the extracted folder.
2. Select your **GDEMU card**, choose **openMenu**, enable **Maple2WiFi** and save the menu to the card. With the console off, put the card back in the GDEMU and turn on the Dreamcast.
3. In openMenu, highlight a game. Press **X** in Folders view or **B** in other views. Choose **Launch with Maple2WiFi**.

### Original disc drive

Burn `Maple2WiFi-Game.cdi` as a disc image and boot it. Wait for **Insert your game** and for the drive to stop. Insert the original game disc, close the lid and press **A**.

![The loader asks for the original game disc.](docs/images/swap.png)

### When you see the game title

Check the title and the patch source. **Launch with patch** is already selected. Press **A** or **Start** to continue.

![Loader 5 found Quake III Arena on the official GitHub source and selected Launch with patch](docs/images/launch.png)

To play without the patch, press **Down** to select **Boot normally**. From there, **Right** selects **More info**. **Up** takes you back to **Launch with patch**. Press **A** or **Start** to confirm your choice.

**Connection** tells you what the game sees. The patch supplies a modem or a Broadband Adapter (BBA) automatically. Open the game's online mode as usual. If it asks for IP and DNS settings, start with automatic settings.

## If you get stuck

| What's happening | What to try |
|---|---|
| I closed the settings page. | Leave online play. Hold the front button for three seconds, release it and open the address on the display. |
| I'm on a different Wi-Fi network. | While offline, hold the front button for ten seconds. The temporary setup network reappears and your saved networks stay intact. |
| I can't find the launch option. | Check that you used the included Card Manager and regenerated the menu with Maple2WiFi enabled. |
| The loader can't find a patch. | Check the game region and version. A translation or modified game may need a different patch. For SD, check the filename too. |
| I keep getting the old patch. | Look at the source on the launch screen. Check the priority of that source in Advanced or [check the log](SERVER.md#check-the-active-package). |
| I can join a game but can't host one. | See [network settings and port forwarding](SD-CONFIG.md). |

Power Smash uses a private game network. The release package includes its [VPN profiles](VPN.md). Wait for **READY** before dialing. Keep the supplied UF2. The profiles are readable from the file, and a firmware build without them won't supply that connection.

For [DCNet](SD-CONFIG.md#dcnet-for-modem-and-broadband-games), double-tap the front button while offline, then hold it for three seconds when prompted. Wait for **Ready**. Repeat to switch back.

## Making your own game or patch?

The [native SDK preview](sdk/README.md) lets you add Wi-Fi to a new Dreamcast game using KallistiOS sockets. It's in the development tree, separate from the release package. You can also [host your own patches](SERVER.md), [publish a source](RELEASE-POLICY.md) or [build the project](BUILD.md).

The project owner directed development and tested on original hardware. ChatGPT 6.3 Astra generated most of the code. See [credits](CREDITS.md) and the [MIT license](LICENSE).
