# Alien Front Online US resident loader

ChatGPT 6.3 Astra developed this proof of concept for Maple2WiFi. It targets **MK-51171, V1.000**, with the original US 1ST_READ.BIN. The original game stays on its own disc. This is a per-build RAM patch. It does not trap G2 reads, emulate a physical modem on G2, install a BIOS hook or support secondary executables like Quake III.

The loader reads the GD-ROM bootstrap and main executable through KallistiOS with openMenu's high-density filesystem patch. It checks the product, version, boot filename, size and stock CRC32. It applies the same probe change, four pointers and Maple driver region as the disc patch, then checks the result CRC32. These checks protect against ordinary version mismatches. Use trusted images. The loader stages a short copy routine in high RAM, shuts KOS down, restores IP.BIN and the executable at their normal addresses and enters the game bootstrap at 0xac00b800. Only the game-side driver needs to stay resident. Reset clears it. The boot sequence was informed by the [Sylverant PSO patcher](https://github.com/sega-dreamcast/sylverant-pso-patcher) and KOS arch_exec_at. No game binary is required in the loader distribution.

## Build

Use the KOS revision and all five KOS patches from the openMenu Virtual Folder Bundle build (KOS v2.1.1, including fs_iso9660). Set KOS_BASE and source the KOS environment. Use an SH-4 toolchain with a matching newlib. Build the normal Maple patch with game/build.py first, or use an existing verified pair. The generator checks both SHA-256 values and emits only the changed ranges. A different compiler build of the game driver may require reviewing and updating the expected output hash.

From this directory with absolute paths in STOCK and PATCHED, run in Bash

```sh
python3 generate.py "$STOCK" "$PATCHED"
cc -O2 -DHOST_TEST loader.c -o check-loader
./check-loader < "$STOCK" | cmp - "$PATCHED"
cmake -S . -B out -DCMAKE_OBJCOPY="$(command -v sh-elf-objcopy)" -DCMAKE_TOOLCHAIN_FILE="$KOS_BASE/utils/cmake/dreamcast.toolchain.cmake"
cmake --build out
mkdir -p cdroot
scramble out/M2W.BIN cdroot/1ST_READ.BIN
makeip -g MAPLE2WIFI IP.BIN
mkisofs -C 0,11702 -V M2W_AFO -G IP.BIN -J -r -l -o boot.iso cdroot
cdi4dc boot.iso Maple2WiFi-AFO.cdi
```

Use the **raw** M2W.BIN for the menu handoff. The CDI uses the scrambled copy. Boot the CDI on GDEMU with the unpatched game in the next slot. Advance the physical drive button once at the prompt. The loader waits for a GD-ROM. If using the custom openMenu build with M2W.BIN embedded, simply launch the stock game normally. Use one method at a time.

## Validation

The host simulation must yield SHA-256 `ff534101e7af0083ad980801f0e27a6a2d764c7af9e9e097801b6e02b27b9514`. It should reject an already patched executable. This does not exercise hardware disc timing, cache state, game startup or the Maple bus. Verify the title screen, dial-up sequence, lobby and hosting separately. The custom launch bypasses the usual openMenu game loader, so its region, VGA and in-game reset options are unverified.
