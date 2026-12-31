# Game patches

Find your game's **region and version** first. The 36 patches below cover 33 games. The loader checks the files used at startup. For what happened during play, see the [hardware notes](#hardware-observations-and-open-issues). A match can't tell you whether a server is still online.

- **Using GitHub?** Leave the official source enabled. The Pico can get the patch for you.
- **Using the adapter's card?** Download the file, rename it exactly as shown in the middle column and put it in `M2W`. For ChuChu Rocket! the full path is `M2W/A6EB61E0.M2W`.
- **Using your PC?** Keep the downloaded name. Put one patch per game revision in the folder you give to [the local server](../../SERVER.md) with `--packages`. Restart the server after changing files.

| Download | SD filename | What the game sees |
|---|---|---|
| [4x4 Evolution (US v1.001)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/4x4Evolution.m2w) | `BB9F7DBE.M2W` | Modem |
| [Alien Front Online (US v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/AlienFrontOnline.m2w) | `54900696.M2W` | Modem |
| [Bomberman Online (US v1.004)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/BombermanOnline.m2w) | `15E2B234.M2W` | Broadband |
| [ChuChu Rocket! (US v1.007)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/ChuChuRocket.m2w) | `A6EB61E0.M2W` | Modem |
| [Culdcept II (Japan v1.008)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/CuldceptII.m2w) | `48EC39BD.M2W` | Broadband (modem for browser) |
| [Daytona USA (US v1.004)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/DaytonaUSA.m2w) | `DF595930.M2W` | Modem |
| [F355 Challenge (US v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/F355Challenge.m2w) | `033893D8.M2W` | Modem |
| [Golf Shiyouyo 2 (Japan v1.006)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/GolfShiyouyo2.m2w) | `764F9F4D.M2W` | Modem |
| [Gundam Federation vs. Zeon, disc 1 (Japan v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/GundamDisc1.m2w) | `BE7D0E20.M2W` | Modem |
| [Gundam Federation vs. Zeon, disc 2 (Japan v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/GundamDisc2.m2w) | `8E53E17D.M2W` | Modem |
| [Hundred Swords (Japan v1.005)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/HundredSwords.m2w) | `AC2997A9.M2W` | Modem · [original disc layout](../../game/runtime/WINCE.md) |
| [Jet Grind Radio (US v1.005)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/JetGrindRadio.m2w) | `EF583C8A.M2W` | Browser only (modem) |
| [NBA 2K2 (US v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/NBA2K2.m2w) | `A7BF16AB.M2W` | Modem |
| [The Next Tetris (US v1.100)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/NextTetris.m2w) | `7564F810.M2W` | Modem |
| [NFL 2K2 (US v1.004)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/NFL2K2.m2w) | `272C55DB.M2W` | Modem |
| [Ooga Booga (US v1.001)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/OogaBooga.m2w) | `92157737.M2W` | Modem |
| [Outtrigger (US v1.003)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/Outtrigger.m2w) | `304D6A18.M2W` | Broadband |
| [Phantasy Star Online Ver. 2 (Japan v1.014)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/PSOv2JP.m2w) | `DA2086BD.M2W` | Broadband |
| [Phantasy Star Online Ver. 2 (PAL v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/PSOv2PAL.m2w) | `5A7CE62F.M2W` | Broadband |
| [Phantasy Star Online Ver. 2 (US v1.004)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/PSOv2US.m2w) | `E41800B2.M2W` | Broadband |
| [Power Smash (Japan v1.002)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/PowerSmash.m2w) | `113EA59D.M2W` | Modem + [VPN](../../VPN.md) |
| [Power Stone 2 (Japan v2.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/PowerStone2.m2w) | `AE4BF7A7.M2W` | Modem |
| [Pro Yakyuu Team de Asobou Net (Japan v1.008)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/ProYakyuuNet.m2w) | `27DB3C77.M2W` | Modem |
| [Quake III Arena (US v0.800)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/QuakeIII.m2w) | `E2972C01.M2W` | Broadband |
| [Rune Jade (Japan v1.027)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/RuneJade.m2w) | `6DC47937.M2W` | Modem · [original disc layout](../../game/runtime/WINCE.md) |
| [Sega Marine Fishing (US v1.001)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/SegaMarineFishing.m2w) | `169F6920.M2W` | Browser only (modem) |
| [Sega Rally 2 (Japan v1.04)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/SegaRally2JP.m2w) | `37446068.M2W` | Modem |
| [Sega Tetris (Japan v2.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/SegaTetris.m2w) | `4998D5E3.M2W` | Modem |
| [Speed Devils Online (US v1.002)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/SpeedDevilsOnline.m2w) | `659A75EB.M2W` | Modem |
| [StarLancer (US v1.002)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/StarLancer.m2w) | `759AEE7C.M2W` | Modem |
| [Star Wars Episode I Racer (US v1.001)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/StarWarsRacer.m2w) | `2BD3B7A1.M2W` | Browser only (modem) |
| [Unreal Tournament (US v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/UnrealTournament.m2w) | `10BA0712.M2W` | Broadband |
| [Vanishing Point (US v1.001)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/VanishingPoint.m2w) | `9DEF3099.M2W` | Modem |
| [Virtual On Oratorio Tangram (Japan v1.012)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/VirtualOn.m2w) | `4C690FF4.M2W` | Modem |
| [World Series Baseball 2K2 (US v1.000)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/WSB2K2.m2w) | `E90C370B.M2W` | Modem |
| [Worms World Party (US v1.001)](https://github.com/eaudunord/Maple2WiFi/raw/refs/heads/main/patches/packages/WormsWorldParty.m2w) | `C8438A5C.M2W` | Modem |

## How the game connects

The last column describes the device the patch provides automatically. You can leave the expansion slot empty or keep your own hardware installed. Start with automatic IP and DNS for broadband. For [DCNet](../../SD-CONFIG.md#dcnet-for-modem-and-broadband-games), select the route before launching. Check DCNet separately for server availability.

- **Hundred Swords and Rune Jade** — The listed builds include server changes for normal routing. Use the original Japanese disc layout. A translated or previously modified image can have the same boot files but different game data. See the [Windows CE notes](../../game/runtime/WINCE.md).
- **Phantasy Star Online Ver. 2** — Choose the matching regional package for gameplay. The browser and network setup utility are unchanged. [Details](../../game/runtime/pso/README.md)
- **Unreal Tournament** includes RGB support. **StarLancer** needs the Packages 03 / WinCE loader or newer.
- **Gundam** has separate patches for the two discs. **Browser only** means the game uses its web browser for network access.

## Hardware observations and open issues

These notes describe what we tested. We still need to repeat the display checks on a console with the release files.

| Game | What was observed |
|---|---|
| Outtrigger US | Direct login worked. On DCNet, the game waited for a slow DHCP reply, obtained an address and exchanged game traffic. Multiplayer stability still needs testing. |
| Jet Grind Radio US | Repeated browser connections, disconnects and returns to gameplay worked. |
| Ooga Booga US | The same modem session carried both VPN and direct lobby traffic. The updated OLED route display still needs confirmation on hardware. |
| Quake III Arena US | Broadband play over Wi-Fi reached the online service. |
| Bomberman Online US | Reached the lobby and created a room. Disconnect can return to the BIOS. |
| ChuChu Rocket! and Daytona USA | ChuChu supports gameplay and browser use. If Daytona stops connecting after browser exit, relaunch it from openMenu. |
| Sega Rally 2 Japan | Reached the server. Test the other Windows CE builds separately. |
| Virtual On Japan | Connected on hardware. Verify that hangup closes PPP and that the next dial succeeds. |

[Installation guide](../../README.md) · [File checksums](SHA256SUMS) · [Developer guide](../../BUILD.md)
