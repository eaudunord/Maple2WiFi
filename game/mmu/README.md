# SH-4 MMU diagnostic 01

ChatGPT 6.3 Astra developed this offline experiment for Maple2WiFi. Launch the
standalone CDI normally from a spare GDEMU slot. Leave OpenMenu, the game and
the Pico firmware in place. No second disc, modem, network or serial cable is
required. Photograph the result, then reset. If it stalls, record the last
screen and which build you used.

* Standard build expects **PASS / 7 exceptions handled**.
* Private AFO build expects **PASS / 8 exceptions handled**. The fifth row
  jumps from count 4 to 6 because the reset routine reads and then writes.
  Keep this generated image and its generated source private.

Each row shows cumulative count, fault address (TEA), exception code (40 read,
60 write) and the wrapper's return value. The last two rows should show
C0600004 returning 10 and C0600000 returning 02, all in hex. These values are
test inputs. VBR and MMUCR should each match across the arrow. A failure
leaves later rows blank or zero. A reset or hang is also a failure.

## Scope

P2 accesses such as A0600000 bypass the SH-4 MMU. The test uses translated P3
addresses and runs a small P1 block with interrupts masked. A mapped control
page must read 55 before each operation. All writes target a private RAM
alias, including the simulated reset at offset 480. Only the final two reads
use P3 aliases of the modem ID registers. No physical modem write is requested.

The miss handler checks the instruction range, opcode, event and address,
uses banked registers and handles the store in the delay slot of RTS by
returning to PR. It implements only the byte instructions in window.S. It
uses one shadow byte, not a modem state machine. The private variant runs
the original 22 bytes at file offset 1fb0cc with the register literal replaced
by a scratch alias. It checks that clearing bit 0 changes A5 to A4.

**Do not install this window as a resident handler.** It invalidates TLB
entries, requires translation initially off, uses a private VBR and does
not preserve the game's full exception state. Stock AFO was observed
executing in P0 and installing its own handlers at VBR 8c00f400. A resident
implementation must handle translated P0 code and data, game vector changes,
store queues, interrupt timing and other exceptions. Existing P2 literals
still need redirection. These tests do not forward traffic or prove that a
whole game can run with translation enabled.

## Build

Use a configured KallistiOS SH-4 toolchain with CMake, scramble, makeip,
mkisofs and cdi4dc. From this directory in Bash, use a fresh output tree.

```sh
src=.
# Optional private variant only, with STOCK pointing to a local US V1.000 dump
# python3 private_leaf.py "$STOCK" private
# src=private
cmake -S "$src" -B out -DCMAKE_OBJCOPY="$(command -v sh-elf-objcopy)" \
  -DCMAKE_TOOLCHAIN_FILE="$KOS_BASE/utils/cmake/dreamcast.toolchain.cmake"
cmake --build out
mkdir -p out/cdroot
scramble out/raw.bin out/cdroot/1ST_READ.BIN
makeip -g M2W_MMU out/IP.BIN
mkisofs -C 0,11702 -V M2W_MMU -G out/IP.BIN -J -r -l -o out/probe.iso out/cdroot
cdi4dc out/probe.iso out/probe.cdi
```

## Flycast verification

Tested with Flycast 36c975e39, interpreter, real BIOS. Enable the GDB server
without waiting for a connection. Attach **after** the result screen appears.
An attached debugger can intercept a TLB miss before the guest. The mapped
non-identity control page also makes Flycast engage full translation.
For a byte-level check use the matching ELF and sh-elf-nm on PATH.

```sh
addr=$(sh-elf-nm out/mmu | awk '$3=="_result"{print "0x"$1}')
sh-elf-gdb -batch out/mmu -ex "target remote localhost:$PORT" \
  -ex "dump binary memory out/result.bin $addr $addr+192" -ex detach
python3 verify.py out/mmu out/result.bin
```

Both builds passed the dump verifier in Flycast. Photographs of the physical
Dreamcast show the same results for diagnostic 01.

| Build | Exceptions | VBR before and after | MMUCR before and after |
| --- | ---: | --- | --- |
| Standard | 7 | 8c01c500 | 00000000 |
| Private AFO | 8 | 8c01c580 | 00000000 |

Both screens show C0600004 returning 10 and C0600000 returning 02.
The AFO count advances from 4 to 6 during the isolated reset routine.
These results cover the temporary MMU window only. Coexistence with a
running game's exception handlers and networking remain untested.

See the [SH7750 hardware manual](https://www.renesas.com/en/document/mah/sh7750-sh7750s-sh7750r-group-users-manual-hardware?r=1055166),
[Flycast MMU](https://github.com/flyinghead/flycast/blob/36c975e39/core/hw/sh4/modules/fastmmu.cpp)
and [Flycast debugger](https://github.com/flyinghead/flycast/blob/36c975e39/core/debug/gdb_server.cpp).
