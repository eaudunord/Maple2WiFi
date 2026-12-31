# Add a source or publish your own

## Add a source on the Pico

A source is a place the Pico can download software from. It could be someone else's website or a PC on your own network. If you're using the official GitHub source, it's already set up.

For another source, ask the developer for its web address. On 0.9.0-beta.2 or later, that's all you need. Upgrading keeps the permissions you've already granted.

1. Open **Advanced > Patch sources and updates > Add source**. Paste the base URL or the URL of source.json and choose **Check source**.
2. Check the address, name and description. Select what you want to allow. **Game patches** starts checked when offered. **Game loader** and **Firmware updates** start unchecked.
3. Check **I trust this source and its developer.** Choose **Add source**, set the priority and select **Save and restart**. Automatic firmware updates are a separate choice.

![A local source asks for permission to supply game patches only](docs/images/trust.png)

Patches and loaders run code on the Dreamcast. Firmware runs on the Pico and can read its settings. Get the address directly from the developer. Anyone can put a familiar name in a description. Use HTTPS for public sites and local HTTP only on a trusted LAN.

The Pico remembers the publisher after setup and verifies each download. If the identity changes, new signatures fail verification. Checking the source again shows a warning. Cancel and confirm the change with the developer before accepting it. A change requires fresh consent and resets automatic updates. Disabling a source stops retrieval and leaves installed software in place.

If **Check source** reports a missing source.json, check that the URL points to the published folder. Older servers need to export again and restart with the updated server code. The built-in official entry needs no setup.

## Publish a folder of patches

From the Maple2WiFi checkout, use Python 3.10 or newer. Install the dependencies once.

```powershell
python -m pip install cryptography lz4
Copy-Item tools/publisher-example my-project -Recurse
New-Item -ItemType Directory my-project/patches
```

Edit my-project/publisher.json. Choose your own short lowercase ID and keep it for future releases. Use a unique display name up to 32 UTF-8 bytes.

```json
{
  "id": "garden",
  "name": "Garden",
  "description": "Community game patches for Maple2WiFi"
}
```

Put your .m2w files in my-project/patches, one per disc digest. Run the same command for each release.

```powershell
python publish.py my-project
```

The tool validates and signs the packages. It prints a new folder such as my-project/public/garden-0-1. **Upload only the contents of that folder** to a static site. Keep the public URL stable across releases. Share the URL where source.json lives. The command makes no network requests.

The tool keeps your signing identity and release history in `~/.maple2wifi/publishers/garden`. Back up that whole directory privately and restore it before publishing from a new PC. Losing it means users must approve a new identity. Never serve the project or your home directory.

Readers can inspect releases.json for declared versions and requirements and index.json for package details. Include [patch audit records](PATCH-SOURCES.md) with files changed and separate resident hook ranges. For quick LAN testing see [the local server guide](SERVER.md).

## When a patch needs specific software

By default a plain package is for official firmware and the official loader. To declare requirements, add a patches object to publisher.json with an entry for **every** .m2w filename. This example accepts either of two loaders on official firmware.

```json
{
  "patches": {
    "demo.m2w": {
      "version": "1.0.0",
      "requires": {
        "loader": ["maple2wifi/loader >=5", "garden/loader >=1.0.0 <2.0.0"]
      }
    }
  }
}
```

Here maple2wifi means the official publisher and garden means the project's own publisher. For another publisher, obtain its source.json from a trusted location and save it as publishers/dcbrasil.json in your project. Use dcbrasil/loader in your rules. This gives your tool a name to use for that publisher. Users still decide which sources to trust.

For specific pairings, replace the requires object with up to four tested combinations. This example excludes Garden firmware with the official loader.

```json
[
  {"firmware": "maple2wifi/firmware >=0.9.0-beta.1", "loader": "maple2wifi/loader >=5"},
  {"firmware": "garden/firmware >=1.1.0", "loader": "garden/loader >=1.2.0 <2.0.0"}
]
```

Both entries in a row must match. Two independent lists are rejected to prevent accidental combinations. The Pico checks the loader that actually booted. An incompatible patch is skipped and lookup continues in priority order. A patch never installs dependencies.

## Publishing a loader or firmware

Add a loader to publisher.json for a loader-only release. Include both sections for a firmware release. Adjust the description for the software you provide.

```json
{
  "id": "garden",
  "name": "Garden",
  "description": "Garden firmware and game loader",
  "loader": {
    "file": "STAGE2.BIN",
    "version": "1.2.0",
    "requires": {"firmware": ["maple2wifi/firmware >=0.9.0-beta.1", "garden/firmware >=1.1.0"]}
  },
  "firmware": {
    "file": "Maple2WiFi.uf2",
    "version": "1.1.0",
    "requires": {"loader": "garden/loader >=1.2.0 <2.0.0"}
  }
}
```

Build the firmware with `M2W_VERSION=1.1.0 bash firmware/build.sh` in the [build environment](BUILD.md). Copy the matching UF2 and [loader](LOADER.md) into the project. Run the same publish command. Test the pair and the disc recovery path before sharing it.

### How to read the example

Garden's loader works with official firmware starting at 0.9.0-beta.1 or Garden firmware starting at 1.1.0. Garden's firmware asks for a Garden loader from 1.2.0 up to, but excluding, 2.0.0. Both sides have to agree. The published firmware records the exact loader it ships with. Publish a new firmware release if you change that paired loader.

Use versions such as `1.2.0` or `1.2.0-beta.1`. Older numbered builds come before these versions. For example, `>=5` includes the old build 5, while `>=0.5.0` leaves it out.

### When you publish again

Give changed files new versions. Keep the same publisher and channel for routine updates. Players have to approve a change to either one.

To go back to an earlier release, restore the old files and requirements. Set `"rollback": true` on each component you're moving back. Remove the flag on the next upgrade. The publishing tool keeps track of the order.

See the [format reference](RELEASE-FORMAT.md) for custom tools, channels, version limits, signed records and verification tests.
