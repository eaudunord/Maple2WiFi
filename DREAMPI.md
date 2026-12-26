# DreamPi bridge

This firmware passes the game's raw Hayes and PPP bytes through a single TCP connection to a Linux pseudo-terminal (PTY). Your existing modem responder and pppd handle the session. The included bridge and optional probe use only the Python standard library.

The bridge always uses DHCP for the Pico. DreamPi assigns the console a separate LAN address, often ending in `.98`. Avoid running a direct adapter at that address while DreamPi uses it.

For [Alien Front Online](game/ALIEN_FRONT.md), keep the DreamPi TCP redirect enabled and forward UDP 7980 to the Dreamcast PPP client address on the LAN.

## Bring up the link

1. [Apply the game patch](patches/README.md) and reserve the Pi's LAN IPv4 address. Follow the [firmware setup](README.md), choose **2** for DreamPi and flash `dist/PRIVATE-Pico2W.uf2`.
2. Copy the dreampi directory to the Pi. From its parent directory run the listener below. Replace PI_ADDRESS and PICO_ADDRESS with their respective LAN IPv4 addresses.

```sh
sudo python3 dreampi/maple_pty.py --bind PI_ADDRESS --allow PICO_ADDRESS
```

The listener binds TCP 20001 and creates `/run/maple-modem` before the Pico connects. The optional allowlist accepts one Pico IP. Use a trusted LAN, restrict access to the Pico and never expose this unencrypted listener to the internet. The bridge has no authentication.

3. For an isolated command test, open a second shell and run the probe.

```sh
sudo python3 dreampi/probe.py
```

4. Put the adapter in D, use a controller in A and select **Internet Game**. A blinking LED indicates Wi-Fi connectivity. A steady LED indicates the TCP session. The probe should report AT commands and a dial attempt. It deliberately returns NO CARRIER to a dial command.
5. **Stop the probe** before starting normal modem handling.

## Integrate with the existing modem service

Start the bridge before starting the service. The service account needs read/write access to the PTY. Configure the device after any USB or UART auto-detection and use the same settings when reopening after PPP. For a pySerial-based handler, an example is

```python
self.usb_serial_port = "/run/maple-modem"
self.usb_baud = 115200
self.usb = serial.Serial(
    self.usb_serial_port, self.usb_baud, timeout=self.usb_timeout,
    rtscts=False, dsrdtr=False, xonxoff=False, exclusive=True
)
```

Skip explicit RTS and DTR changes on this PTY. Use the resolved slave in the existing pppd command, for example `os.path.realpath(self.usb_serial_port)`, with `115200 local nocrtscts`. Retain working addressing, DNS, echo, authentication, routing and CONNECT timing options. The handler must relinquish the slave before pppd reads it and resume only after pppd exits. Preserve any PPP bytes immediately following CONNECT.

The link stays open on TCP disconnect. Use PPP echo timeout or an equivalent link-loss check. A fresh TCP connection clears queued PTY bytes. The adapter retries if the listener starts late and bounds each pending TCP connection attempt to eight seconds. If an established stream or Wi-Fi link fails, hang up and dial again once connectivity returns. Old session bytes are never intentionally replayed into the next call. The bridge removes its link on Ctrl+C. If a crash left a stale link, check its target and stop the old process before restarting. Use `--link PATH` for an alternate link, and update the probe and modem handler accordingly.

## Isolate failures

- **No TCP connection** — Check port D, wiring, LAN addresses, listener and firewall.
- **Connection but no AT response** — Check the PTY permissions, single-reader rule and whether another service selected a USB or hardware UART.
- **CONNECT but no network** — Check LCP and IPCP in pppd logs, then DNS and routes. Retry after disconnecting cleanly. A failed established socket needs a fresh dial.
