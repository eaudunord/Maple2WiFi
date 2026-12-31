# Choose a way to patch a game

Start by checking whether the game loads another program. A change to the first program can disappear when you enter the browser or return to the game. A **hook** lets your code run at a particular point, such as when the game finishes loading a file. The part that stays in memory is called the **resident**.

## What works today

| Goal | Author input | What runs on Dreamcast |
| --- | --- | --- |
| Change bytes in the initial executable once | Original and edited GDIs in Universal Dreamcast Patcher | MWP1 applies the edits at launch. No extra code stays in memory. |
| Reapply edits in known executable transitions | Original GDI and a folder of same-size edited executables | MRL1 with a generated module table and reload hooks |
| Install custom behavior after a compatible startup | Native SH-4 resident, linked with its hooks and data | MRL1 with the same fixed launch contract |
| Change the launch contract itself | Requires new loader support or a separately validated bootstrap | No general placement or startup instruction format yet |

For a one-time change, follow the [export guide](PACKAGES.md). If the game reloads a file, put your edited copy under `edits/` using the same folders and filename as the disc. Leave unchanged files out. Install the [build tools](RELOAD.md) and run this from the repository root.

```text
python game/runtime/reload.py game.gdi --inspect
python game/runtime/reload.py game.gdi trial.m2w --files edits --label "Translation trial" --manifest trial.json
```

Keep `trial.json` private. The report can include local paths and bytes from the original game. Editing the report won't change the patch.

Test the route a player takes. Open the browser from the menu, leave it and start it again. A game may load a font, unpack a script or read an archive in a way the resident never sees. If that replaces your changes, a match in the report won't catch it.

## What the loader expects from your code

The [loader](../shared/package.h) accepts one package per launch. The 128-byte header uses little-endian integers. End offsets below are exclusive.

| Bytes | MWP1 | MRL1 |
| --- | --- | --- |
| 0..4 | ASCII MWP1 | ASCII MRL1 |
| 4..8 | Original primary executable length | Same |
| 8..12 | Total bytes including header | Same |
| 12..16 | Nonzero run count | Even entry offset inside payload |
| 16..48 | SHA-256 of original 32 KiB IP.BIN concatenated with original primary executable | Same |
| 48..80 | SHA-256 of resulting primary executable | SHA-256 of resident payload |
| 80..128 | Printable ASCII launch label, 1 to 47 bytes, NUL padded | Same |

MWP1 runs are a 32-bit file offset, 32-bit byte count and that many replacement bytes, in ascending order without overlap. The entire package must fit in 32 KiB. MRL1 has a tighter limit. Its payload is a flat linked image copied into a zeroed 16 KiB region at `0x8c004000..0x8c007fff`. Include zero-initialized storage in the memory budget. The loader checks payload length. The linker and author must account for the full runtime footprint.

The loader replaces the 32-bit word at primary executable file offset `0x2c` with `0x8c004000 + entry_offset`. The offset in the header selects a function **inside the resident**. It cannot move the resident or change the word the loader replaces. Verify the original startup sequence and save its continuation at build time. A matching source digest alone says nothing about whether the game uses that word as an entry pointer. Native code runs with console privileges. Use trusted bundles only.

### Worked example from Daytona USA

The first menu-probe build used 3,700 payload bytes and occupied 5,228 bytes at runtime. Its first executable installs reader hooks and redirects the standalone modem ID and reset checks. The browser (`2_DP.BIN`) and gameplay (`DAYNET.BIN`) have separate modem bindings. For example, one reader pointer in `1ST_READ.BIN` is at file offset 50852. The builder verifies the original bytes `2e fe 1b 8c` and resolves the replacement to the linked `after_read` symbol. This site belongs to that specific revision.

[reload.py](reload.py) builds the per-module write sets, resolves symbols and replays the writes against original bytes on the PC. [reload.c](reload.c) identifies a staged module using its first 256 bytes, available length and full module CRC32. It checks the complete set of ranges and alignment before writing. A zero-length Fix selects a four-byte word. A positive length selects a byte array stored in the resident. The runtime checks module CRCs, while individual original bytes are checked during the build. A missing or ambiguous match leaves that image alone. The resident has to survive every transition for the next hook to run.

## Proposed authoring recipe v1 (design only)

No current command reads this JSON. The example describes one pointer binding from the Daytona plan. The component name is illustrative. A complete component must also define its dependencies, calling convention, continuation and other required sites.

```json
{
  "version": 1,
  "startup": "katana-low-v1",
  "components": ["sega-reader-v1"],
  "modules": [
    {
      "path": "1ST_READ.BIN",
      "when": "each-original-load",
      "writes": [
        {
          "op": "bind32",
          "offset": 50852,
          "expect": "2efe1b8c",
          "symbol": "sega-reader-v1.after_read"
        }
      ]
    }
  ]
}
```

1. **Select a source.** Supply the original GDI separately. Derive the package identity and module digests from it. Pin reviewed source and module hashes for reusable recipes. Reject an unknown version, component, symbol, trigger or operation.
2. **Choose a startup profile.** The existing profile requires verified Katana startup and the low region. An automatic export should use a known compatible profile or explain why it cannot establish one. An author targeting a different startup must specify the exact original entry site, expected bytes, continuation, destination region, alignment, zero-fill and lifetime. Require a loader that supports that profile.
3. **Build one plan.** Combine automatic file diffs and requested components on the PC. Use module-relative byte offsets. Allow same-length guarded byte replacements and aligned little-endian pointer bindings to exported symbols. A pointer binding requires an existing pointer slot. Instruction detours need separate validation of displaced instructions, branch range, delay slots and return behavior. Reject conflicting edits, missing dependencies, ambiguous matches and excess memory use before export.
4. **Choose when edits run.** Boot-only edits can use MWP1 when no resident is needed. For each-original-load edits include every required intermediate launcher, even unedited ones. Resolve addresses relative to the actual staged image. Reapply only to a verified original. Report unsupported paths explicitly. Keep any persistent code and replacement data available until the last dependent reload.
5. **Emit the smallest supported package.** Compile compatible plans into existing MWP1 or MRL1. A new pre-launch format needs coordinated support in the loader, patch server and firmware cache validator. Older clients should decline it and offer stock boot. Validate all destinations and preimages before touching live memory. Keep the stock launch path available on failure.

PSO Ver. 2 illustrates the boundary. The US startup was observed executing at `0x8c00412a`, inside the default resident area. Preserve the IP.BIN map patch at offsets `0x150..0x1b9` inclusive. A viable profile needs a proven safe bootstrap and a verified later installation point for the gameplay driver. Selecting a different MRL1 entry offset cannot provide that. The [PAL package](pso/README.md) uses a temporary handoff and installs the driver into the gameplay image.
