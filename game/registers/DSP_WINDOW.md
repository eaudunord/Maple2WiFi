# AFO DSP Window 07

> Historical development notes. Private test files and launch scripts mentioned here are outside the public release. See the [current checkpoint](../../CHECKPOINT.md) for setup, including the downloadable game packages.

Diagnostic build for stock US v1.000. Power down and back up the menu.
Replace slot 01 only. Keep stock 02, the AT Trace 06 Direct firmware
and the existing PC debug server. Use controller A and Pico D. Start
with the modem disconnected. Try Online once. Allow five seconds after
any error. If it connects, check the lobby, then disconnect and redial.
Use Compare.cmd for the most recent AT6 transcript. Keep logs private.
Restore the previous 01 to roll back.

## What changed

At the native DSP read and write entry points, check whether the resident
MMU window is installed. Reuse it for nested calls. Outside that window,
execute the same helper inside a temporary mapping, then restore the
previous state. This also covers direct calls and tail branches to those
entries. The original DSP readiness test, busy polling and timeout remain.
The build checks both displaced prologues against the stock game.
The native DTE entry points remain intact. Six additional words change
in RAM. This is specific to this AFO revision.

## Reading the existing debug log

For this image only, the AFO4 errors field includes diagnostic flags.
Use the low four bits for the existing error codes. Add 16 if a read
needed a new window and 32 if a write needed one. A value of 48 means
both paths ran successfully as far as these checks can tell. Bit 64
means the busy bit was still set after a protected outside call.
Zero can mean the game used only the pre-existing windows. Inspect the
AT6 transcript and PPP status separately. The flags are cumulative per
boot. No new Pico or PC software is required.

## Reproduction

Use the build instructions in README.md and add --at-trace --dsp-window
for this hardware loader. For a private Flycast fixture add --bench
--dsp-probe. To run the negative control, omit --dsp-window but retain
--bench --dsp-probe. For a command-only comparison use --at-trace --bench.
Let the game run past 700 Maple ticks before checking the stopped guest.
The synthetic operation is compiled only in the emulator probe build.

## Evidence

Replaying the console's initial AT, ATZ, speaker setup and dial with CRLF
passed on the previous emulator bench. Injecting one DSP write outside
the timer at tick 155 without protection left register 1D at A3, caused
zero intercepted writes and produced Data Pump Error Code 0000051E.
With both entries protected the same write caused eight intercepted
writes, returned control register 03, and read back 5A from address 3FE.
MMUCR was zero before and after. Both diagnostic flags were observed.
The native driver replied CONNECT 19200 and transferred 263 bytes each
way, including all byte values. The 105-byte AT reference uses a simulated
carrier. The earlier hardware trace matched all 35 command bytes through
dial and the first 53 reply bytes before diverging at the error.

This proves the failure mechanism in a controlled emulator test. It does
not identify the console caller. Confirm with a new hardware trace.
No external server or Wi-Fi connection was exercised in Flycast.
