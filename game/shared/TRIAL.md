# Maple2WiFi compatibility test 01

Experimental standalone boot disc by ChatGPT 6.3 Astra. Use trusted, stock game images. A match means the loader found a supported library in the initial executable. Only console testing can confirm behavior.

## Try a game

1. Place Maple2WiFi-Trial-01.cdi in its own GDEMU slot immediately before the stock game. Select the test disc first. Use controller A and the existing configured Direct Pico on D.
2. When prompted, press the drive's next-image button once. The loader reads the selected GD-ROM. It expects 1ST_READ.BIN up to 6 MiB.
3. Photograph the scan screen or optionally press **Y** with a VMU in slot A1. Keep the VMU connected during the write. The one-block file M2W-xxxxxxxx uses the executable CRC32 as its suffix. Existing files are never overwritten. A failed save does not enable launching a rejected game.
4. Release the buttons. **A** installs a complete match in RAM and launches. **B** stops before installation. Reset to leave the stopped screen. Unmatched games require a normal separate boot. No automatic compatibility approval is recorded.
5. For the first unlisted test use **ChuChu Rocket! US v1.007**. Expect CRC 83E2CA42 and Katana / direct ID. Test gameplay first. The separate browser loads another program which this disc does not intercept.

## Report results

Include product, version, CRC, displayed status, console region, modem fitted or removed, firmware mode, last game screen and Pico status. Report boot, dial, PPP, lobby, gameplay, disconnect and redial separately. For failures include the exact error and delay. Do not include Wi-Fi credentials. No automatic upload occurs.

The optional VMU save contains a pre-launch text report including the library offsets and addresses. On an exported raw VMS file the ASCII payload starts at byte 128. A partial match can show candidate offsets even though launch is blocked. The save cannot record a later crash or connection. No writes to Pico flash or GDEMU storage are implemented.

## Developer notes

Build the shared loader with -DM2W_TRIAL=ON in a separate CMake build directory. Follow README.md for the boot disc steps, using the volume name M2W_TRIAL. The default loader retains its release checks. Compile trial_check.c with the generated driver.h on the include path and pass a stock IP.BIN and 1ST_READ.BIN. Assertions must be enabled.

An unlisted product must match one complete Katana layout including DTE callbacks, timer, Maple finalizer and context, ID handling, and the modem storage block. The direct-ID layout uses P1 pointers and a different event offset. Known product mismatches remain blocked. The installer repeats validation immediately before applying changes. The fingerprints do not establish exclusive storage ownership, disc authenticity or runtime compatibility. New library families require separate implementation and validation.
