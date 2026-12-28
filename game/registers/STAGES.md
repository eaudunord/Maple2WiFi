# AFO Stages 03

Diagnostic variant of Registers 02. Build with --stages instead of --bench.
Only the startup label and diagnostic indicators change in purpose. Keep the
same Direct firmware and stock AFO in 02. Replace the menu in 01, boot
without a modem and try Online. Note the startup color, the color during
Establishing connection and the last color before resetting. Include the
Pico display. Start from power off for each test. The counters survive a
retry, so the indications describe the whole boot.

| Border | Evidence observed |
| --- | --- |
| Pink | Waiting for both ID probes |
| Green | Startup self-test and ID probes passed |
| White | Setup entered |
| Yellow | Modem begin entered |
| Violet | Timer called at least once |
| Orange | Dial triggered, awaiting Pico CONNECT |
| Spring green | Pico CONNECT consumed, waiting for carrier |
| Cyan | Emulated carrier asserted |
| Blue | Native driver sent at least one decoded data byte |
| Red | Self-check failure, refused MMU window, framing or overflow error |
| Magenta freeze | Unsupported MMU fault |

An earlier timer or carrier indication stays visible after hangup. Red
takes priority. No color proves a successful PPP login. Restore Live MMU
01 to return to the working DTE implementation.

Registers 02 hardware report: green at boot, Pico idle, connection stalled,
then modem not responding and modem not detected. On a separate Flycast
bench, ATZ and ATM1L3H0 each returned OK. Direct dialing returned CONNECT
19200. The selected speed index was 10, converted to rate code 14. The
capability code was 32 (33,600). The bench uses synthetic callbacks and
cannot establish which settings or code path the console used.
