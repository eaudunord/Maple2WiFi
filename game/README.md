# Patch Quake III Arena (USA)

**[QuakeIII-Maple.dcp](../patches/QuakeIII-Maple.dcp)** works with both Direct Wi-Fi and DreamPi bridge firmware. Use the same patched disc when switching modes. If you already have the working Maple image, no update is needed.

## Apply with Universal Dreamcast Patcher

1. Download [Universal Dreamcast Patcher](https://github.com/DerekPascarella/UniversalDreamcastPatcher/releases/latest) for your platform. Open it and select **Apply Patch**.
2. For **Source disc image**, browse to your clean retail US Quake III Arena disc. With a GDI dump, select the `.gdi` descriptor and keep all the tracks beside it. Do not use a serial-patched image, a custom-map build or a different region.
3. For **DCP patch file**, choose `patches/QuakeIII-Maple.dcp` from this project. If you downloaded the repository ZIP, extract it first. Leave the DCP intact.
4. For **Patched disc image output folder**, select a separate destination. Choose **GDI** for **Patched disc image format** to reproduce the tested workflow.
5. Click **Apply Patch** once. Expect one patched file, zero overwritten files and zero added files.
6. Copy the entire generated `QuakeIII-Maple [GDI]` folder to your loader, keeping `disc.gdi` and all tracks together. With your configured Pico in port D and a controller in A, choose **Internet Game** and use the dial-up account.

If patching fails, check the original release and confirm the patch was downloaded as a binary file. The patcher also accepts CUE/BIN and CHD input. Only the US GDI-to-GDI workflow was verified here. See the [patcher's instructions](https://github.com/DerekPascarella/UniversalDreamcastPatcher#readme) for format details.

## Verification

The included 1,629-byte DCP contains only `QUAKE3/Q3_USA.BIN.xdelta`. Its SHA-256 is `c834e81973eae5d9e161888e7dcf00af9901cff4ea35ea5fc537166f853bab6c`. The DTR revision passed a byte-for-byte delta decode. Universal Dreamcast Patcher v2.1.8 rebuilt the earlier US GDI with only the game executable changed among 477 filesystem files. Track positions can move during the rebuild, so compare the executable hash rather than the whole image.

| File | SHA-256 |
| --- | --- |
| Stock Q3_USA.BIN, 1,316,164 bytes | `42b40b4f2e94b56f16d81fbb132987a48f231a5d02962d0498e8e5a917cdd5ae` |
| DTR build | `5a05aa297c2fd3dba80a801716c3607bb9d3e774f0df994539701a5439bad1f6` |

## Optional developer build

Only rebuild if you change the driver. Use Python 3, xdelta3 and an SH-4 cross toolchain. The tested build used sh-elf-gcc 13.2.0 and xdelta3 3.0.9. Put xdelta3, sh-elf-gcc, sh-elf-ld, sh-elf-nm, sh-elf-objcopy and sh-elf-objdump on PATH. Use `--prefix` for another executable prefix, `--xdelta3` to specify the encoder, or `--no-dcp` to skip packaging. GCC version changes may produce a different binary.

### From the stock executable

Extract QUAKE3/Q3_USA.BIN from your own disc. Replace the example input path below.

```sh
python3 game/build.py "input/Q3_USA.BIN" --out build/game
```

The builder disables xdelta application headers and secondary compression, packages the delta at its disc-relative path, then decodes the archived delta against stock and checks every output byte. Apply the resulting DCP as above.

### From a full GDI

Use the original US 20-track GDI with separate 2352-byte sectors, zero file offsets and the game at LBA 548308. Put EDCRE 1.1.0 on PATH or specify its executable with `--edcre`. Provide space for a complete second disc copy.

```sh
python3 game/build.py "input/disc.gdi" --out build/full
```

Boot `build/full/disc/disc.gdi` with its adjacent track files. The script regenerates Mode 1 EDC/ECC, checks every raw track and compares the ISO file inventory. The verified layout contains 477 files and six modified sectors at LBAs 548440, 548866, 548869, 548947, 548948 and 548949.

Both build options require a new or empty output directory. Only share the verified delta-only DCP. Keep the full executable, disc, disassembly and qa.json private. The linker may warn about the intermediate ELF's combined read/write/execute segment. The game loads a flat binary with embedded writable state.

See [transport notes](../PROTOCOL.md) for hook locations and limits.

## Compatibility survey

Use the [read-only scanner](../tools/COMPATIBILITY.md) in `tools/compat_scan.py` to compare original modules with the Quake III and AFO driver signatures before planning a port.
