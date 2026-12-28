# AFO Telemetry 05

Power off, back up slot 01, and replace it with the supplied 01. Keep stock
US v1.000 AFO in 02. Use the matching Direct telemetry firmware on the
Pico 2 W in port D. Use the configured PRIVATE UF2 locally only. It contains
Wi-Fi settings. A blank template must be configured before flashing.
Use the existing debug_server.py listener on the configured LAN PC, UDP
47980. Run only one copy. Check for M2W1 heartbeats, then AFO4 lines after
the game starts. Try Online once and wait five seconds after the error.
No border colors are needed. Restore your previous 01 and firmware to revert.

## Reading the log

AFO4 reports the furthest observed stage during this boot. Timer means
the service function ran, enabled means the DTE gate opened, poll means
the driver asked for input and command means it received bytes. The
ok-marker, init and dial-marker labels detect K on output and M or D
on input respectively. These are hints for AFO's usual AT sequence.
They do not prove a complete command or a working carrier.

Compare successive samples. A moving tick with a stationary timer means
the Maple finalizer is active while modem service is not advancing.
The enabled flag is current. get and put count bytes accepted by the
original callbacks before dialing. Counters wrap. post=3 means POST
completed. setup is the last initialization result. errors is a bit mask
with values 1 for refused window, 2 for occupied TLB, 4 for serial error
or queue overflow and 8 for full DSP table.

## Transport

Every 16 Maple list finalizations while the serial session is closed,
the diagnostic menu appends a port D request. Its six data words are
AFO1, 0x04100001, ticks/timer, register reads/writes, stage/enable/resets/errors
and post/setup/get/put. The two counter pairs use 16 bits each. Remaining
fields use 8 bits each. Words use the existing Maple byte order. Operation
4 has its own reply and does not open a link or affect retries. The Pico
keeps only the latest pending sample. During an open link normal session
and PPP diagnostics take over. Packet loss is possible. No AT text or
payload bytes are included. Existing network logs may contain peer IPs.

## Reproduction

Follow the Registers 02 build instructions with --telemetry. Use
--telemetry --bench only in the Flycast fixture. Build Direct firmware
from the matching sources and configure with --debug-host and the custom
template. The prebuilt standard firmware predates this experimental feature.
Flycast passed boot and generated a sample at tick 400. A separate bench
passed the native command sequence and all-byte test. tests/test_direct.c
checks the pre-session LAN output using that sample. Hardware pending.
