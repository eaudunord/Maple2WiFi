# Alien Front Online • AT Trace 06

> Historical development notes. Private test files and launch scripts mentioned here are outside the public release. See the [current checkpoint](../../CHECKPOINT.md) for setup, including the downloadable game packages.

Private diagnostics for US MK-51171 v1.000. Keep the menu, personalized
UF2, transcripts and logs private. AT commands and responses go unredacted
over the LAN to the Direct debug host. The hex encoding is reversible.
Use a trusted LAN. The diagnostic menu also sends these frames on port D.

1. Flash the matching PRIVATE-Direct-AT.uf2 to the Pico 2 W. Keep the
   previous firmware and menu for rollback.
2. Power off. Replace 01 on the test card. Keep the stock game in 02,
   the controller in A and Pico in D.
3. Use one existing debug_server.py listener on UDP 47980. Watch for
   M2W1 and AFO4 status. Boot from power off and try Online once.
   Wait five seconds after an error so repeated AT6 blocks can arrive.
4. Run Compare.cmd in the private test package, or run
   python at_trace.py LOGFILE --reference flycast.bin. The existing
   server saves AT6 as hex. The decoder displays the original commands,
   echoes and replies with line endings escaped and compares each direction.
   For a fresh trace, reboot the game. Restore the working menu and
   firmware after testing.

## Reference and limits

The Flycast reference uses test callbacks with a scripted reset, init
and dial. The native game driver produces the responses. The adapter
connection is simulated. Hardware may legitimately use different
commands. Compare the first difference in each direction.

The first 256 combined ASCII bytes of this boot are retained in order.
The game-to-modem capture ends at dial handoff. Modem replies continue
through the newline after CONNECT. Capture stops on buffer full or a
non-text byte, including the PPP flag. No PPP payload is needed.
Operation 5 extends the status sample with length, stop reason and one
64-byte block. Bit 7 marks modem output. Stop codes 0 through 3 mean
open, CONNECT, full and non-text. The schedule repeats every 64 Maple
ticks, with a separate reply address. It uses one transaction every 16
ticks while idle or for about eight seconds after new bytes during an
active connection. Missing blocks are reported rather than filled in.

Build the Registers 02 project with --at-trace, adding --bench for a
private emulator fixture only. Build Direct from matching firmware source
and configure the debug host. Use the updated live/menu.py packer.
For this larger loader two identical background files share an extent.
META.DAT moves to the freed space so the loader can use one additional
sector. All 186 other track 05 file contents were checked against the
original menu. The original card image is untouched.
