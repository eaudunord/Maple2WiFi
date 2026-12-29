# Game packages

For installation see the [game list](../../patches/packages/README.md) or [local server guide](../../SERVER.md). This page describes the format for developers.

To document your own packages and generate a static index, see [Community patch sources](../../PATCH-SOURCES.md). The draft manifest sits alongside existing packages and does not alter their binary format.

## Matching a disc

The loader hashes the full 32 KiB IP.BIN followed by the boot executable. For a Katana game the executable is normally 1ST_READ.BIN. For [Windows CE](WINCE.md) it is the entire 0WINCEOS.BIN, including the load record. This identity does not cover every asset on the disc.

The adapter uses the first four bytes of the SHA-256 digest as eight uppercase hex digits in the SD filename. The loader checks the full identity. Keep only one package per identity on a server. Each launch selects a single package. Packages are executable code and must come from a trusted source.

## Choose a format

- **MWP1** writes edits to the first executable once. The loader verifies the resulting hash before launching. Later reloads can replace these edits.
- **MRL1** installs a resident program in the 16 KiB window beginning at `0x8c004000`. It can recognize known executable transitions and reapply verified changes. Games that use this memory need separate review.

Both formats have a 128-byte header. The total size limit is 32 KiB. The [loader implementation](../shared/package.h) checks lengths, hashes, edit boundaries and entry offsets. The [server](../../patch_service.py) checks package structure before sending it.

## Creating a patch

The Maple2WiFi export feature in modified builds of Universal Dreamcast Patcher handles same-size changes to the initial Katana executable. Keep the original layout, boot sectors and other tracks unchanged. The GUI cannot export arbitrary assets or additional executables. A large translation that replaces external data needs a pre-translated image and its own matching networking package.

For more complex changes, see [authoring hooks](AUTHORING.md) and [reload support](RELOAD.md).
