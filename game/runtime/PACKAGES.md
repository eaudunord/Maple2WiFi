# Game packages

A `.m2w` file contains the changes for one release of a game. If you just want to play, [find your release in the game list](../../patches/packages/README.md). If you're making a patch, decide which files need changing and when the game reads them. You can [add notes and a download list](../../PATCH-SOURCES.md) without changing the patch file.

## Matching a disc

The loader hashes the full 32 KiB IP.BIN followed by the boot executable. For a Katana game the executable is normally 1ST_READ.BIN. For [Windows CE](WINCE.md) it is the entire 0WINCEOS.BIN, including the load record. This identity does not cover every asset on the disc.

The short SD filename helps the Pico find the file. For example, `E2972C01.M2W` uses just the first four bytes of the US Quake III digest, written as eight uppercase hex digits. The loader still checks the whole SHA-256 value. A change to another file on the disc can escape this check.

Keep one package per disc identity on a server. The loader runs one package at a time. Only use code from people you trust.

## Choose a format

- **MWP1** writes edits to the first executable once. The loader verifies the resulting hash before launching. Later reloads can replace these edits.
- **MRL1** installs a resident program in the 16 KiB window beginning at `0x8c004000`. It can recognize known executable transitions and reapply verified changes. Games that use this memory need separate review.

Both formats have a 128-byte header. The total size limit is 32 KiB. The [loader implementation](../shared/package.h) checks lengths, hashes, edit boundaries and entry offsets. The [server](../../patch_service.py) checks package structure before sending it.

## Creating a patch

The Maple2WiFi export feature in modified builds of Universal Dreamcast Patcher handles same-size changes to the initial Katana executable. Keep the original layout, boot sectors and other tracks unchanged. The GUI cannot export arbitrary assets or additional executables. A large translation that replaces external data needs a pre-translated image and its own matching networking package.

For more complex changes, see [authoring hooks](AUTHORING.md) and [reload support](RELOAD.md).
