# Release format reference

Use the [source and publishing guide](RELEASE-POLICY.md) for normal setup. This reference covers custom publishing tools.

## What the Pico checks

If two people both publish Loader 5, can one replace the other? The version number alone can't answer that. The Pico compares versions only for the same component, publisher and numbered channel. Two websites can carry the same signed release.

When you add a source, the Pico reads its public key from `source.json` and remembers it when you save. That key identifies the publisher even if the website changes its name. A mirror that sets `updates` to `official` uses the built-in key for loaders and firmware.

Grant firmware permission only to someone you trust to run arbitrary software on the Pico, including access to its settings. Game loaders and patches run on the Dreamcast. Disabling a source stops future retrieval from it. Removing a key does not uninstall an already verified component. An explicit SD loader import still accepts the built-in legacy official signature. Community loaders on SD need an enabled authorized key.

### Which combinations can run together?

- A patch lists one to four complete firmware and loader combinations. Both fields of the same row must match. Independent lists could accidentally authorize an untested combination.
- A loader lists accepted firmware ranges. A policy-bearing firmware lists accepted loader ranges. Both must agree. An existing official firmware with only a numeric minimum continues to enforce that floor and the loader's declaration.
- A paired update names one exact loader descriptor. A mirror must serve both files, including a separately signed dependency. Each signing key needs user authorization. A firmware cannot supply its own trust list or cause the Pico to visit an arbitrary URL. Manual Check reads the pinned loader index without writing to flash. Apply checks it again. An incompatible pair is rejected before staging.
- The Pico checks automatic offers in priority order. Changing either installed publisher or channel requires manual approval. There is no recursive dependency installation. A patch never triggers an update. If a patch fails a check, lookup continues in source order within the existing launch deadline.
- Patch matching uses the loader reported at Dreamcast handoff. The stock bundled recovery path is treated as the original official channel. A missing handoff cannot satisfy a policy. An old bundled image cannot stand in for a newer stored loader. Keep the recovery button and the original disc wire format when building a new bootstrap.
- Plain existing packages are for the original ecosystem. A declared package carries its requirements alongside the unchanged game package. The Dreamcast still receives the original bytes. Keep the full [audit record](PATCH-SOURCES.md) with each release, including hook boundaries and evidence.

### Example

| Firmware | Game loader | Result for the example patch |
| --- | --- | --- |
| Official 0.9.0-beta.1 | Official build 5 | Accepted |
| Official 0.9.0-beta.1 | Community 1.2.3 | Accepted |
| Community 1.1.0 | Community 1.2.3 | Accepted |
| Community 1.1.0 | Official build 5 | Rejected |

See [patch.json](tools/policy-example/patch.json), [loader.json](tools/policy-example/loader.json) and [firmware.json](tools/policy-example/firmware.json). Replace the example IDs beginning 1111 and aaaa with your actual firmware and loader IDs. The official channel 0 ID is b230d9dcc7a684ac9dda436b09dc6a14. For each range, min is inclusive and before is exclusive. Omit before for an open upper bound. Unknown fields, wildcards, incomplete combinations and unsupported protocols fail authoring validation.

## Low-level commands for custom tools

Use Python 3.10 or later with cryptography and lz4. Keep private signing keys outside the source tree and server folder. Use a stable P-256 key and choose a stable channel number, for example 0 for stable and 1 for test. Replacing a key or changing a channel creates a new identity. Include source.json at the site root. Use patch_http.source_info to create it with the same identity and channel as the published files.

```sh
python release_policy.py --public firmware-public.pem --channel 3
python release_policy.py --public loader-public.pem --channel 7
python release_policy.py --version 1.1.0
python release_policy.py --component patch --check tools/policy-example/patch.json
```

The public key shown for the source is the 65-byte uncompressed point in hex. The publisher ID is the first 16 bytes of SHA-256 over that point followed by the channel as a little-endian uint32. The Pico tracks up to 16 firmware and 16 loader identities in internal storage. It rejects new identities at capacity. Removing a source or restoring preferences does not erase the history. A reset retains release provenance and replay history while clearing user settings. Do not allocate a new channel per release.

The version format supports MAJOR.MINOR.PATCH with optional -alpha.N, -beta.N or -rc.N. Major is 0 to 127, minor and patch are 0 to 255, and N is 0 to 84. Build metadata and arbitrary prerelease strings are unsupported. The four bytes from most to least significant are major plus 128, minor, patch and stage. Stage is N, 85+N, 170+N or 255 for a stable release. The old positive build numbers below 2^31 sort before semantic versions. Use a higher generation to announce a rollback and set rollback to true. Never replace a published version with changed content.

1. Prepare your loader and policy files. The stage must implement the current handoff, patch format and mode marker. The command writes the signed index, compressed loader, SD image and readable metadata.

```sh
python loader_feed.py STAGE2.BIN build/loader --key loader-private.pem --release 1.2.3 --generation 1 --policy loader.json
```

2. For a coordinated firmware release, compile the policy-aware Pico firmware with the encoded version. The compiled minimum of 1 enables the paired bank layout. The signed policy supplies the actual publisher and version limits. Keep the official trust root when building a fork that wants to recognize official releases. Use a trusted existing policy-aware Pico for the first community install. A bare USB flash does not provision a signed release identity.

```sh
M2W_RELEASE=$(python release_policy.py --version 1.1.0) M2W_MIN_LOADER=1 bash firmware/build.sh
python publish_release.py firmware.json dist/Maple2WiFi.uf2 build/loader build/site --key firmware-private.pem --loader-public loader-public.pem
```

3. For a loader-only source, place the loader output under loader/ at the site root. For a patch source, create policies.json mapping each package filename, including its .m2w extension, to its entire patch policy object. Use a separate new directory for SD output. SD files are locally trusted with the same compatibility rules. They do not include the HTTP signature.

```sh
python patch_http.py --packages build/my-patches --policies policies.json --site build/site --key patch-private.pem --export-only --sd-dir build/card/M2W
```

4. Host the public site directory as static files. A single source row uses a single custom key. If firmware and loader use different keys, enable another loader-authorized source with the loader key and a different URL. The exact loader must also be present in the firmware site. Save the source configuration and check for updates. Keep the previous package available until the new pair has booted successfully.

## Wire records

All policy integers are unsigned little-endian. Each 24-byte range contains publisher ID, min, then before (zero for unbounded). Rules occupy 104 bytes with protocol 1, channel, then four ranges. Unused rows are zero and must be last. Loader index bytes 100 through 127 hold the first 28 bytes of the rules digest. The signed descriptor is 192 bytes followed by the rules. The Pico strips the metadata when answering the frozen Maple request. SD LOADER.BIN adds the compressed payload after the index.

M2W4 uses the signed M2W3 line with a hex rules field immediately before the tag. The descriptor hash covers the signed 192 bytes, including the rules digest. Full downloads use the existing content-addressed paths. M2W2 and M2W3 remain usable for official devices and mirrored releases. Catalog tag verification is separate from firmware freshness. A valid older channel may serve patches without offering a downgrade.

Patch HTTP objects use the original 64-byte signature over a 208-byte policy followed by the raw package. The policy contains M2WREQ01, encoded patch version, protocol 1, then four pairs of ranges in firmware and loader order. The public index includes the readable policy. The SD representation omits only the signature.

## Reproduce the checks

Run these from the project root. The fixture directory must be new and empty. Tests use ephemeral keys, synthetic stage contents, simulated flash and mocked transport.

```sh
python tests/test_release_policy.py
mkdir build/policy-test
python tests/test_release_policy.py --fixture build/policy-test
M2W_POLICY_SITE="$PWD/build/policy-test" bash tests/test_ota.sh
```

Set PICO_SDK_PATH as in [BUILD.md](BUILD.md). The scripts perform no deployment. Confirm actual boots, the B override, an offline disc swap and the trial reboot on hardware before distributing a build.

## Checking the existing catalog

With the repository index and patch packages present, tests/test_ota.sh also runs the catalog test. It verifies the original signed objects and a temporary community publication with explicit requirements. It checks full disc digests, package structure, the Dreamcast header and each 192-byte Maple page. It exercises the official Pico Loader 5 handoff and the embedded Loader 5 handoff. It also checks that firmware with minimum loader 5 returns a miss for bundled Loader 4.

For a staged test kit, run the following from the repository in the same Linux environment. Set M2W_CATALOG_KIT to the absolute kit path to add the kit checks to the suite.

```sh
M2W_CATALOG_KIT="$PWD/../dist/current" bash tests/test_ota.sh
```

The kit check compares SD and server files against PATCHES.json and verifies the four LAN sources. This is a transport and compatibility test. Launching games and checking actual patched executable output still require the matching game revisions.
