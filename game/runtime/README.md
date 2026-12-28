# Daytona USA US v1.004 · Runtime 01

For the experimental multi-executable builder and its test results, see [Reapplying edits across executable loads](RELOAD.md).

For the newer Unreal Tournament, Power Smash and Sega Rally 2 experiments, see [Flycast port trials](PORTS.md).

Experimental Maple2WiFi build by ChatGPT 6.3 Astra. Keep the local test menu private. It contains assets from the existing openMenu bundle. The game and configured firmware are separate.

## Hardware test

1. Use a spare GDEMU card. Copy the test package's 01 directory to the root. This is a single-game menu. Keep your normal card and AFO test intact.
2. Put the stock three-track US Daytona USA GDI (MK-51037 V1.004) in 02. Name its descriptor disc.gdi and keep the track filenames it specifies. Use the original image without a serial or DCP patch.
3. Use a controller on A and the Pico 2 W with the existing configured Direct firmware on D. No firmware update is required. Use a spare VMU if testing saves or changing browser settings.
4. Launch Daytona normally. Watch for the Maple2WiFi disc check and driver verification. If the loader waits for a disc, check the folder order and disc type.
5. Choose online play. Look for a brief green border as DAYNET starts. Check controls, then try to connect and record the Pico status and any error.
6. Power cycle, launch Daytona again and start its separate browser. Look for cyan and repeat the connection test. A red border indicates an unrecognized executable at the expected entry point. Some displays crop the border.

Record the last screen and whether the Pico left idle, reached PPP CONNECTED or disconnected. A failed web page or server lookup after PPP is a separate result. No server redirection has been added here.

## How it works

The boot loader verifies the IP area and main executable before staging changes in RAM. The resident occupies 0x8c00c400 through 0x8c00d7ff. Startup stack fill begins at 0x8c00d800, leaving 7 KiB below the initial stack pointer. No MMU traps are used.

The main program has both an embedded launcher and a disc-loaded launcher. The resident recognizes specific loader images and checks a 256-byte prefix followed by the whole module CRC at handoff. Unknown modules receive no library edits. A different loader, a return to the main executable or heavy stack use can still displace the resident. Start each test from a fresh boot.

The build scans the two original modules for Katana DTE table layouts, Maple list finalization, timer and modem identity references. At runtime it uses the resulting allowlist. DAYNET.BIN (af9f880d) and 2_DP.BIN (e90c9114) share a Maple transport. The DreamKey profile additionally initializes its rings, signals readiness and updates carrier from its original CONNECT parser result. The loader integration and disc layout remain specific to this release.

## Developer checks

In a private working directory place the extracted stock IP.BIN (32 KiB), 1ST_READ.BIN, DAYNET.BIN and 2_DP.BIN. Run Python on game/runtime/build.py with the SH-ELF tools on PATH. Pass a KallistiOS CMake toolchain file as the first argument to also build kosbuild/M2W.BIN with Ninja. The generated main.ram is a private reference image. Do not distribute it or commit game files. The optional menu.py takes the original private AFO-only 01 folder, the compiled loader and a new output 01 path. It checks for that specific menu layout.

For Flycast debugging, symbols lists _report. Its words 1, 4, 7, 10 and 11 count handoffs, identify the profile (1 gameplay, 2 browser), show the module CRC, count Maple list updates and count DTE open attempts respectively. A running list callback alone does not establish dial or network success.
