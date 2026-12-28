# Resident memory and patch library investigation

See [developer packages](PACKAGES.md) for the implemented diagnostic subset.

## Power Smash trial

Run `low_trial.run(g,go,until,directory)` in the isolated Flycast harness with the SH toolchain on PATH and the private PS build directory. The temporary build leaves the stock stack fill unchanged. The debugger injects it during bootstrap and invokes the game's disc transitions. This bypasses OpenMenu handoff.

The trial uses 0x8c004000 through 0x8c0053d3 including state and alignment. Checks at gameplay, browser and returned gameplay compare immutable code and an 11,308-byte guard up to 0x8c008000. They verify the original stack floor at 0x8c00c000 and live driver bindings. Snapshots cannot exclude transient writes.

For production, copy the separately staged resident after KOS shutdown. Zero BSS and synchronize caches. Preserve IP.BIN at uncached 0xac008000. Version the new layout, with entry offset, image length and memory span bounded by the loader. Existing server and loader checks assume 0x8c00c400. Preserve old entries during migration. DCLOAD conflicts with this region. Multidisc persistence is outside this trial.

## Paired Pico 2 W storage

Flash ranges exclude the end address.

| Range | Use |
| --- | --- |
| 0x000000 to 0x002000 | Partition metadata and reserved space |
| 0x002000 to 0x100000 | Firmware A |
| 0x100000 to 0x1fe000 | Firmware B |
| 0x1fe000 to 0x200000 | Gap |
| 0x200000 to 0x212000 | Two 36 KiB cache slots |
| 0x212000 to 0x400000 | 1,976 KiB unallocated by this layout |

Check for existing user data before provisioning. Each RAM bank holds a full 32 KiB bundle. CAT1 uses 9,216 bytes including up to 32 mappings. RES1 uses a 1,536-byte directory for up to 23 choices and 22,016 bytes of payload. Revision 11 uses 20,708 bytes in total.

## Proposed workflow

1. Keep PC development packages, a FAT32 microSD library and a known-good flash fallback. Pin one package revision throughout a session. Read SD in the background and serve buffered pages on the Maple core with busy and retry handling.
2. Treat the menu product as a hint. OpenMenu command 33 decimal sends a memory card function word, 12 bytes of ID and optionally 128 bytes of title to enabled compatible memory cards. The serial can be edited or normalized. Maple2WiFi uses command 0x80 on D and can query directly from M2W.BIN.
3. Read the mounted disc before lookup. Index by raw product, version, disc and boot filename. Require size and SHA-256 for each target. Verify IP.BIN for layout-dependent hooks and keep raw metadata separate from display sanitization. Return matching choices only. Never auto-apply translations by library similarity.
4. Begin with data edits to the staged executable. Require package author and version, sorted non-overlapping offsets, expected original bytes and output digest. Discard the staged image on failure. No permanent hook is needed for initial edits. Treat executable packages as trusted code. Reject conflicting modifications.
5. Reapply secondary module edits at reload. Other assets require a separate file or sector overlay and throughput tests. Large SD capacity alone cannot deliver arbitrary assets at disc speed.
6. Separate private settings, packages and firmware. Keep Wi-Fi import explicit and exclude credentials from exports and logs. Require confirmation, board validation and authenticated update images before using the inactive firmware slot.

See [OTA layout](../../firmware/ota.json), [flash cache](../../firmware/resident_cache.h), [server](../../patch_service.py), [catalog](../shared/catalog_match.h) and [resident reader](../shared/resident_pull.h).
