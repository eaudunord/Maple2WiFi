# Maple2WiFi Stream 01

Experimental initial executable loader by ChatGPT 6.3 Astra. The private Direct UF2 contains local network credentials. Keep it off public repositories.

## Console test

1. Keep the previous firmware for rollback. Flash PRIVATE-Direct-Stream01.uf2 to the Pico 2 W. Leave the adapter on port D and a controller on A.
2. On a spare GDEMU card put Maple2WiFi-Stream01.cdi in its own slot immediately before the complete stock ChuChu Rocket! US v1.007 GDI. The older Trial 01 CDI embeds a driver and cannot test this protocol.
3. Select the stream disc. At the drive prompt advance once to ChuChu. Expect CRC 83E2CA42 and a Katana direct ID match. Y optionally writes the scan to VMU A1 before the transfer. A starts the transfer. B stops.
4. A successful transfer launches the game. Green can be brief or cropped. Try online gameplay, dial, disconnect and redial. Record the last screen and Pico status. The separate browser is outside this test.
5. Red indicates a missing, mismatched or invalid response. Orange indicates the Maple controller was busy or timed out. Reset and reload the disc on either failure. A partial transfer can change the modem block in RAM. The loader will not enter the game after failure. It never writes to the game image.

## Memory and protocol

The scanner stages the original executable as before. After KOS shuts down the transfer routine copies that image into final RAM. It runs from the uncached alias at 0xacf00000 with interrupts masked. All requests occur before the game starts. The loader chooses the length, destination, expected CRC, fixups and hook sites locally. Use only a trusted Pico. CRC32 detects accidental mismatches and does not authenticate executable code.

The PS01 request is four wire words in big-endian order, 03c0e080, 50533031, zero-based frame index and driver CRC32. A reply contains 33e0c081, 50533031, CRC32, index and 192 data bytes padded with zeros. The receiver retries missing or wrong headers up to three attempts per chunk. It writes only the expected bytes to the modem slot and checks the full image in place. Only then does it clear the remaining slot, relocate the driver and redirect the pointers. The normal SH-4 bootstrap handoff resets the caches.

The measured build uses 1,764 bytes for the disposable receiver including plan and relocation metadata, a 24-byte DMA request list and a 208-byte reply. Reserve room for a full Maple reply in the DMA scratch area even though the receiver consumes only 208 bytes. The compiler reports a 56-byte receiver stack frame. These temporary addresses are available to the game after handoff. No extra complete driver copy is staged on the console. The 1,390-byte driver uses eight replies and occupies 3,540 bytes including BSS and alignment in the original 3,988-byte block. The generic transfer was also tested with 5,120 bytes in a separate host buffer. A larger driver still needs a sufficiently large verified destination.

This first build provides one driver and two recognized library layouts. It does not keep a patch manager alive during gameplay. Secondary loads need an independently verified handoff and available DMA scratch space.

## Rebuild and checks

Use the shared README toolchain with a dedicated CMake build directory and -DM2W_STREAM=ON. Build the CDI from that directory as described in README.md. The generator writes driver.h and patch_frames.h. Build the Pico in another directory with -DMAPLE_DIRECT=ON and -DM2W_PATCH_DIR pointing to the absolute directory containing patch_frames.h. Use configure.py direct --template with the resulting blank maple_net.uf2. Build both sides together after changing the driver. The default firmware and the default shared loader do not enable streaming.

Compile stream_check.c with the generated headers on the include path and assertions enabled. Pass original IP.BIN and 1ST_READ.BIN paths. This test compares the complete game image with the embedded installer and exercises dropped, stale and damaged frames. Only the host comparison test includes both representations of the driver.
