# Alien Front Online US • Registers 02

Experimental OpenMenu boot build by ChatGPT 6.3 Astra for Maple2WiFi.
Keep generated disc images, game binaries and test fixtures private.

## Hardware test

1. Power off. Back up slot 01 or use a spare card. Replace **01** with the
   supplied AFO-only menu. Keep stock MK-51171 US v1.000 in **02** with
   disc.gdi and its original tracks. Do not apply a DCP.
2. Controller in A, working Direct Pico firmware in D. Use the same network
   settings. Start with the modem removed. No new firmware is needed.
3. Launch AFO. "Registers 02 verified" confirms the staged executable CRC.
   Wait for the temporary green border at startup, check controls and try
   Online. Overscan can hide the border.
4. Amber means dialing or waiting for the adapter, cyan means emulated
   carrier, blue means at least one decoded outbound byte. Only the adapter
   can confirm PPP. Record the last border color, Pico status and game
   screen if it stalls. Red means a failed startup check, framing error
   or overflow. Magenta means an unsupported fault and requires a reset.
5. If the lobby loads, try a match and then disconnect and redial. For
   rollback power off and restore your previous Live MMU 01 menu.

## Scope

15 words change in the staged executable. The stock DTE callbacks and
original modem code block remain. The loader redirects the dial format
to request direct mode (AT\N1DT), wraps modem entry points and the timer,
redirects ID and register references and hooks the Maple list finalizer.
The native driver runs its self-test, loads its modules and processes AT
commands. The resident supplies two POST responses, sparse DSP state,
download checksums, selected line signals and FIFO behavior. It services
the game's interrupt routine from the modem timer. The Pico receives a
synthetic ATDT1111111 and supplies CONNECT. The guest sees a simulated
19,200 bit/s carrier. No telephone number is dialed on a real line.

The DSP FIFO carries LSB-first 8N1 bits. The resident inserts idle marks
and translates those frames into the existing 512-byte Maple rings.
The timer services at most 16 FIFO bytes per direction per invocation.
This can limit throughput. The game dial format uses a fixed dummy
number to bound the command size and select direct mode.

## Limits

This is an AFO-specific proof of concept. The MMU intercepts selected P3
aliases during short-lived windows. It cannot trap arbitrary P2 traffic
or G2 DMA. The resident uses the IP.BIN staging area 8c008400–8c00b7ff.
It assumes VBR 8c00f400, translation off, slots 0–16 free, and no
conflicting TLB entries. The window masks interrupts, maps game RAM,
handles selected SH-4 byte instructions and restores VBR, MMUCR and
the selected slots. Exception diagnostics such as TEA can change.
Timing, startup delays and memory reuse on hardware are unverified.
Register semantics follow observed AFO accesses. Reference material
includes Flycast's [register definitions](https://github.com/flyinghead/flycast/blob/36c975e39/core/hw/modem/modem_regs.h)
and [modem behavior](https://github.com/flyinghead/flycast/blob/36c975e39/core/hw/modem/modem.cpp).

## Building

Use Python 3, sh-elf tools, KallistiOS, CMake and Ninja in a fresh private
build directory. Set REG to this source directory, STOCK to the extracted
stock executable and TOOLCHAIN to your KOS toolchain file. ORIGINAL_MENU
is the original AFO-only menu slot used by Live MMU 01 before updating its
loader. ORIGINAL_GDI is the unmodified five-track GDI descriptor.

```sh
python "$REG/build.py" "$STOCK" "$TOOLCHAIN"
python "$REG/../live/menu.py" "$ORIGINAL_MENU" kosbuild/M2W.BIN 01
python "$REG/../live/fixture.py" "$ORIGINAL_GDI" kosbuild/M2W.BIN flycast-test
```

Use the fixture only in Flycast. It substitutes for GDEMU disc queuing.
For the serial bench, use a separate build directory, append --bench
to the build command and create only the fixture. Never install that
version on a card. Attach the interpreter debugger after 500 Maple ticks
to avoid intercepting the guest's TLB misses. Pass a guest memory reader
(address, length) and the generated symbols path to check.py's check().

## Verification

Flycast 36c975e39, interpreter, private fixture. The bench triggered the
original DTE API with test callbacks and simulated the adapter at the
queue boundary. It observed CONNECT 19200, then verified 263 bytes each
way (seven-byte markers and all 256 values in opposite orders). At tick
994 there were 83,436 register reads and 44,693 writes with no recorded
faults or overflow. This excludes the Wi-Fi connection and PPP session.

The separate hardware loader passed the boot check at tick 381 with two
ID probes, 30 register reads, two writes and a successful native POST.
Its trace starts at 8c009f80. Host checks accepted the stock executable
and rejected reapplication. A clean rebuild reproduced the loader hash.
Real hardware, live dialing, PPP and game servers remain unverified.

| Artifact | SHA-256 |
| --- | --- |
| Stock executable | d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b |
| Staged executable | b57eb36291892f68eeb7ef5f8721d779d74b5c828eed3505720235fc0f7b9f23 |
| Hardware M2W.BIN | 4eb4285c37f094dcb4e5951a51c0ad044ba39f650bce3b1bee39b3da30e6a689 |
