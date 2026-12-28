# Serial access without soldering

A Raspberry Pi (tested on a 3B+) replaces the USB-serial adapter. Its UART is 3.3 V. Header `6J2` on the box takes male Dupont pins, held at an angle and taped.

![Wiring](images/wiring.png)

| Pi, outer row | Box `6J2` |
|---|---|
| pin 6, GND | square hole, GND |
| pin 8, TX (GPIO14) | second hole, RX |
| pin 10, RX (GPIO15) | third hole, TX |
| nothing | fourth hole, 3V3 |

Pi pins 2 and 4 carry 5 V.

## Power rule

Never drive the box's RX while the box is off. The AmbiHack author lost a CBU this way, probably by latch-up.

- The Pi drives TX while it boots. Keep the TX wire off until the Pi is prepared.
- Preparing the Pi: stop `serial-getty@ttyAMA0`, silence the kernel console, then `pinctrl set 14 ip pn`.
- Switch GPIO14 back to `a0` only while a tool is talking to a powered box.

## Backup

```sh
ltchiptool flash read -d /dev/ttyAMA0 -B 115200 -b 115200 -t 600 beken-72xx dump.bin
```

Then press `6S2` once. A full 2 MiB read takes 3 to 4 minutes. A second read straight after needs no button.

Read twice and compare. Restoring the backup has not been tested.

**Keep the dump private.** It holds the Wi-Fi password and the Tuya keys of the box.

## ESP32 (not tried yet)

Header `5J1`, front side, left to right: GND (square), RX, TX. Same three wires and same power rule as above.

1. Hold `5S1` while powering the box, then release it.
2. `esptool --chip esp32 -p /dev/ttyAMA0 read-flash 0 0x400000 esp32.bin`

The [action-hdmi-sync-box](https://github.com/matiserv/action-hdmi-sync-box) project reads and writes the ESP32 this way on the BK7238 version.
