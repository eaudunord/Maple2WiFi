# Library patch strategies

See [Flycast port trials](../game/runtime/PORTS.md) for Unreal Tournament, Power Smash and Sega Rally 2. The current scanner also inventories 2_ACC.BIN and GINXFER.BIN. The counts below refer to the original 2_DP.BIN survey.

Experimental work by ChatGPT 6.3 Astra. These are offline results. No new releases have been added to the whitelist. The loader, Pico firmware and stock discs are unchanged.

## Reproduce the survey

Use a trusted local GDI manifest from the [compatibility scanner](COMPATIBILITY.md) with a modules mapping for each disc. Use matching generated driver.h and catalog.h from a [shared loader build](../game/shared/CATALOG.md). Run from the repository root, substituting the build directory and local inputs.

```sh
cc -O2 -Igame/shared -Ibuild/shared tools/layout_probe.c -o build/layout_probe
python3 tools/library_plans.py manifest.json build/library-plans.json --prior results.json --probe build/layout_probe
python3 tests/test_library_plans.py manifest.json build/library-plans.json
```

Keep the report local. It includes small preimages from the supplied files. The prior check requires all prior title/module pairs and their SHA-256 hashes. Omit --prior for a new survey. Besides the manifest entries the tool checks the boot file, 2_DP.BIN, SG_DPLDR.BIN, WC_DPLDR.BIN and MAIGO.BIN including subdirectories. This is not an exhaustive search for packed browsers or alternate filenames.

The Markdown table summarizes each disc. In JSON, katana.match 1 means the current library scanner accepted the module. Value 2 identifies the experimental cached-address variant. Both run the generated installer on a temporary copy and check readback. Value 0 rejects the module, even if some offsets are populated. Offsets are file-relative, timer and context are absolute, and simulated_crc describes the host copy. An overlay result records the existing Daytona detector's layout in build.py order. It does not prove that the boot program actually enters that module. A carrier result alone cannot authorize a browser patch.

## First gameplay target

Power Smash JP and JoJo's Bizarre Adventure use a cached DTE table with Close at Open + 330 and SetEvent at Open + 450. The G2 helper literal has two consumers 424 and 400 bytes earlier. The existing alias-based matcher expects another combination. The [experimental matcher](../game/shared/cached_probe.h) checks the code bodies, literal users, timer, Maple end-of-list call, context, identity and the same 3,988-byte slot. It rejects extra aligned modem ID literals. Daytona DAYNET has the shorter pair too, but additional readers and a different probe body. Preserve its separate overlay path until those users are traced.

Start with Power Smash in Flycast. Trace stock Open, timer and SetEvent before redirecting. Watch the slot for other users, verify the callback queue across CONNECT and IPCP, then follow Iwango's handle handoff, idle echo, close and second dial. Keep the proven Pro Yakyuu SCIF model as a behavioral reference. JoJo additionally needs the separate lobby checked and a PPP-to-peer transition. A successful memory install says nothing about direct peer dialing.

## Browser and return strategy

The 53-disc survey found 35 copies of 2_DP.BIN across 14 distinct hashes. ChuChu, Daytona, F355, Jet Grind Radio, Sega Marine Fishing and US PSO v2 pass the stricter DreamKey checks. F355, JGR and Marine Fishing share one exact browser. Their different boot programs must still establish where and when to arm it.

The browser plan resolves its DTE table, event and ring state, CONNECT return, status byte, timer, Maple context, identity, stack fill and private exit literal. Stream a relocated browser driver only after confirming the low-RAM range and cache flush at handoff. Never transplant ChuChu's absolute addresses. US PSO has a different exit offset. Verify carrier on success and failure, a coalesced first PPP frame, close and redial.

All six distinct launcher and return images share a 300-byte window around the final transfer. At file offset 0x362 the code loads the pointer at 0x8c00e004, dereferences it and jumps through R0. The two literals have earlier consumers. Leave the literals alone. A possible interception point is the last transfer after copy, preserving the live destination and delay slot. Check the exact launcher and destination hashes before arming, then check the newly loaded executable before publishing. Never assume a fixed RAM base from a filename.

Trace JGR first for the shared browser. Compare actual reads of SG_DPLDR and MAIGO, destination and entry, stack watermarks and surviving resident bytes across two complete cycles. The five matching discs besides ChuChu contain MAIGO.BIN. Let their stock loader perform any return it owns. ChuChu's observed lookup failure and BIOS command 3 are specific to that path. Keep normal boot and unrecognized exits intact.

## Other families

| Scope | Next transport boundary and required evidence |
|---|---|
| Japanese Dream Passport and PAL PSO | Group by exact module digest. Resolve ring reset, parser status and ID readers separately. A Daytona overlay lead or carrier signature alone is insufficient. |
| Star Wars Racer and Unreal Tournament | PlanetWeb builds differ. UT's browser passes the current Katana scanner. Verify ATI0 identification, command completion and stock page handoff individually. UTDC has separate serial debug ownership. |
| Bomberman, Vanishing Point, Culdcept, Golf, Outtrigger | Trace timer and finalizer variants, modem slot references and stock disconnect behavior. Preserve translations and game-level fixes. A launcher alone does not establish browser presence. |
| Ooga Booga, Pro Yakyuu, Virtual On | Use prior replacement contracts to map short writes, carrier order and receive servicing. Resolve NET_DLL at load time. Check echo service and repeated dialing. |
| NBA, NFL and WSB 2K2 | Trace VCModem callbacks in MAIN or WSB2K2 and per-screen servicing. Verify idle LCP independently for WSB. |
| PSO gameplay | Resolve regional DP_ADDRESS and companion loads separately from 2_DP. Preserve map fixes and interrupt restoration on hangup. |
| Capcom KDDI | Keep registration, PPP matching, teardown, peer dial and return to matching distinct. Verify bounded retries and ownership before supporting peer play. |
| WinCE | Trace the registered serial stream driver, RAS and Maple scheduling in each OS image. Prototype a stream backend while retaining the game's modules. Treat Sega Rally 2's transparent tunnel separately. |
| F355 link | Preserve local link selection. Its timed non-PPP transport requires separate Pico support. |

Run cold boot, failed dial, redial, idle, disconnect, return and repeated transitions before considering a whitelist entry. Log the actual loaded hash and stage. Do not infer multiplayer support from a login.
