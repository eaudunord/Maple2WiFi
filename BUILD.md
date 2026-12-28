# Building and testing

For normal setup, [configure the included templates](README.md) and [apply the game patch](patches/README.md). The remaining instructions are for development. Run commands from the repository root in Bash on Linux or WSL.

## Optional Pico 2 W rebuild

Install Git, Python 3, CMake, a native C/C++ compiler, Make, and an Arm bare-metal toolchain with newlib. The tested compiler was Arm GNU 14.2.1. Ensure `arm-none-eabi-gcc` is on PATH. A fresh example using the tested SDK revision is

```sh
git clone https://github.com/raspberrypi/pico-sdk.git ../pico-sdk
export PICO_SDK_PATH="$(cd ../pico-sdk && pwd)"
git -C "$PICO_SDK_PATH" checkout 079c6f39023649b154152db30f1d781e884879bc
git -C "$PICO_SDK_PATH" submodule update --init lib/cyw43-driver lib/lwip lib/tinyusb
bash firmware/build.sh bridge
bash firmware/build.sh direct
```

The first build may download picotool. Use `PICOTOOL_FETCH_FROM_GIT_PATH` for an optional shared SDK build cache. The two CMake build directories default to build/bridge and build/direct. Set BUILD_DIR to change the build root and JOBS to control parallelism. Both builds target pico2_w with the standard wireless module.

The build writes blank templates to `dist`. To use a local build, explicitly select its file. Without `--template`, setup always uses the bundled firmware and verifies its SHA-256.

```sh
python3 configure.py bridge --template dist/maple_net-template.uf2
python3 configure.py direct --template dist/QuakeIII-Direct-template.uf2
```

The setup script modifies only the reserved configuration fields in the UF2 payload. An SSID is 1–32 encoded bytes and a WPA2 passphrase is 8–63 encoded bytes. **Flash the generated private UF2**, keeping a backup of the firmware it replaces. Templates contain no Wi-Fi configuration.

## Host tests

Use Linux with Python 3 and GCC. The TCP and direct tests also need the SDK checkout above. Run with assertions enabled. Set `SANITIZE=1` for the TCP and direct shell tests to enable GCC AddressSanitizer and UndefinedBehaviorSanitizer on the host.

```sh
python3 tests/test_configure.py
bash tests/test_display.sh
python3 tests/test_protocol.py
python3 tests/test_bridge.py
bash tests/test_tcp.sh
bash tests/test_direct.sh
```

- The display test simulates SSD1306 writes for both modes and checks page contents, idle traffic, timer wrap, both addresses and missing or disconnected panels. Raw page buffers are saved under `build/display`. Screen orientation and physical I²C timing require hardware testing.
- The protocol test simulates DMA and connects the actual list builder to the firmware exchange code. It runs both game variants and covers both byte orders, exact retries, expiration, reused session IDs, sequence wrap and close under backpressure over 132,000 transactions. Use a Linux host supporting low-address non-PIE executables.
- The bridge test temporarily listens on loopback TCP 20001. Stop any other listener on that port. It checks 131,096 bytes each way in each of three sessions.
- The TCP script also tests static address conflicts, retries, reconnects and a simulated UPnP gateway with lease renewal, existing rules, conflicts and error responses. It never connects to your router. The TCP test runs the firmware bridge against a real lwIP loopback listener. It covers delayed startup, clock and ring wrap, remote close, simulated Wi-Fi loss and redial.
- The direct test uses two lwIP PPPoS peers and a simulated network interface. It checks Hayes responses, address and DNS negotiation, 371 offline UDP round trips, simultaneous TCP to the lobby and a separate gameplay server, LAN destinations, port reuse, TCP table pressure, DNS routing and incoming UDP 7980, maximum payload, invalid checksums and lengths, browser bursts, expired replies, carrier loss and redial.
- Optional `bash tests/test_direct.sh --live` sends an actual DNS query and protocol 43 master request through host sockets. It depends on external servers and may fail independently of the offline tests.

## Evidence and remaining tests

The current templates have passed host tests and still need a hardware retest. Keep a copy of your previous private UF2 for rollback. Both original modes reached an online Quake III game server in user hardware tests. The DreamPi test used the game browser. The direct implementation also returned 24 entries during a separate live host query. Server availability changes.

For a new board or port, check controller input, browser refresh, joining, sustained play, idle time, hangup, repeated dials, link loss and recovery. Test VMU saves and other peripheral activity under load. Host tests cannot establish physical timing or frame-rate impact.

## Optional private build

See [PPP VPN diagnostic](VPN.md) for a separate build that requires operator permission and private profiles.

See [paired OTA firmware](OTA.md) for the optional Pico 2 W partitioned USB installer and subsequent LAN updates.

## Dual-Direct checkpoint build

For [openMenu setup](CHECKPOINT.md) use the [included installer](firmware/templates/Dual-Direct.uf2). To rebuild, use Pico SDK 2.3.1 with submodules, an Arm embedded GCC toolchain, CMake, Python 3 with cryptography and picotool. The three generated headers under firmware/catalog freeze the Direct catalog ABI and frame data. They are also the inputs for setup_server.py. Keep them together with whitelist.json. No pairing key or vendor image is needed.

```sh
cmake -S firmware -B build/dual-direct -DCMAKE_BUILD_TYPE=Release \
  -DMAPLE_DIRECT=ON -DM2W_BBA=ON -DM2W_TIMING=ON -DM2W_USB_ETH=ON \
  -DM2W_SD_CONFIG=ON -DM2W_OTA=ON -DM2W_DUAL_BOOT=ON \
  -DM2W_PATCH_DIR="$PWD/firmware/catalog"
cmake --build build/dual-direct --parallel
python3 dual_boot.py build/dual-direct/maple_net.uf2 build/Dual-Direct.uf2
```

Flash only the final installer through BOOTSEL. The optional vendor slot stays untouched. See [dual boot](DUAL-BOOT.md) before changing layouts. The [companion fork](https://github.com/eaudunord/openMenu-Virtual-Folder-Bundle/blob/main/MAPLE2WIFI.md) ships the matching menu executables. Rebuilding the diagnostic loader from scratch also requires generated game-specific inputs from your own images. The current default shared CMake target alone will not reproduce the distributed loader.

For the offline Python and host DMA tests, run `python3 -B -m unittest discover -s tests` in Linux with GCC and UDP loopback port 47980 available. The loopback test starts its own listener.
