# Testing a game

Follow the [release instructions](README.md) and check the [game list](patches/packages/README.md). Connect, return to the game's menu and connect again. If the second attempt fails, tell us how far you got each time.

To compare the patches on your card with the online source, put **SD card** first in **Advanced** and save. Check that the TV shows **SD card**. Try the same game with **eaudunord GitHub** first and record the difference.

![The TV identifies the game, loader and patch source](docs/images/more.png)

## What to send back

Copy these lines into your report. If anything went wrong, include the exact message from the TV or adapter and the last thing you did before it appeared.

```text
Game, region and version
GDEMU or original drive
Loader number, patch name and source
Connection (Direct, VPN or DCNet)
First connection
What happened after returning to the menu and reconnecting
```

If you can reproduce a problem, turn on **Log to SD card**, save and try it again. Wait a few seconds before switching off. Check `M2W/DEBUG.LOG` and `M2W/DEBUG.OLD`. Share only the relevant lines. Remove personal information, passwords, keys and network addresses. Keep settings backups private.

![In Advanced, choose Log to SD card to record a problem without a PC](docs/images/logs.png)

## Other things worth trying

- **Original disc drive.** Did the drive stop at the swap prompt? Did the loader recognize the game after you pressed A?
- **Sega Marine Fishing US v1.001.** This patch covers the browser. Does the controller feel slower when you open the browser, leave it or reconnect? This still needs checking on a console.

We haven't tested every game on hardware. See the [hardware notes](patches/packages/README.md#hardware-observations-and-open-issues) for what we know.
