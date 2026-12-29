# Install

Wires are needed once, about an hour in all. After that, both chips update over Wi-Fi.

> [!CAUTION]
> Done on one box, a 6204000102. A mistake can brick it, and putting the stock firmware back has not been tested. Check the model and the Wi-Fi module first: see [Compatible boxes](../README.md#compatible-boxes).

## What you need

- A computer with macOS or Linux
- A Raspberry Pi with its header, tested on a 3B+
- Three male to female Dupont wires. No soldering: they are held at an angle in the holes, with tape
- The 12 V supply of the box

## 1. Build

```sh
firmware/setup.sh
cp firmware/esphome/secrets.example.yaml firmware/esphome/secrets.yaml   # then edit it
firmware/build.sh
firmware/esp32/build.sh
```

## 2. Prepare the Pi

Follow [Serial access](serial-access.md) to free its serial port. **Read the power rule there: never drive the green wire while the box is off.**

```sh
python3 -m venv ~/syncbox/venv
~/syncbox/venv/bin/pip install ltchiptool esptool
```

Copy these files to `~/syncbox`:

- `firmware/esphome/.esphome/build/opensyncbox/.pioenvs/opensyncbox/firmware.uf2`
- `build/opensyncbox-esp32*.bin`

## 3. The ESP32

![The three wires on header 5J1 and on the Pi](images/wiring-esp32.jpg)

| Wire | Box, `5J1` | Pi |
|---|---|---|
| Violet, ground | square hole, next to `5J2` | pin 6 |
| Green, Pi to box | middle hole | pin 8 |
| Orange, box to Pi | last hole | pin 10 |

The four empty holes are `5J2`: do not use them.

1. Box off, green wire idle (`pinctrl set 14 ip pn`), plug the wires.
2. Hold `5S1`, power the box, release. Then `pinctrl set 14 a0`.
3. [Back up](serial-access.md#esp32) the stock firmware.
4. Write, application first and bootloader last, so that a failure leaves the old bootloader in place:

```sh
cd ~/syncbox
esp="venv/bin/esptool --chip esp32 -p /dev/ttyAMA0 -b 115200 --before no-reset --after no-reset"
$esp erase-region 0x9000 0x17000
$esp write-flash 0x20000 opensyncbox-esp32.bin
$esp write-flash 0x8000 opensyncbox-esp32-partitions.bin 0xf000 opensyncbox-esp32-ota-data.bin 0x1000 opensyncbox-esp32-bootloader.bin
```

5. `pinctrl set 14 ip pn`, then switch the box off.

## 4. The Wi-Fi module

![The three wires on header 6J2 and on the Pi](images/wiring-wifi-module.jpg)

| Wire | Box, `6J2` | Pi |
|---|---|---|
| Violet, ground | square hole, farthest from the USB port | pin 6 |
| Green, Pi to box | second hole | pin 8 |
| Orange, box to Pi | third hole | pin 10 |
| Nothing | fourth hole, 3.3 V | |

1. Box off, green wire idle, plug the wires.
2. [Back up](serial-access.md#backup) the stock firmware. It holds the keys of your box: keep it private.
3. Box on, then:

```sh
cd ~/syncbox
pinctrl set 14 a0
venv/bin/ltchiptool flash write -d /dev/ttyAMA0 -B 115200 -b 115200 -t 1200 firmware.uf2
pinctrl set 14 ip pn
```

4. While it says it is connecting, hold `6S2` for about 2 seconds. Writing takes 2 minutes.
5. Delete `firmware.uf2` from the Pi: it holds your Wi-Fi password.

**No answer?** It was a bad contact each time. In the photo above, the green pin does not seem to be fully in, and the chip stayed silent until the green and orange wires were pushed back in. If the writing stops halfway, start it again: the chip can still be written.

## 5. First start

1. Green wire idle, box off, wires out. Close the case.
2. Plug the player into `HDMI IN`, and `HDMI OUT` into the TV or the soundbar.
3. Power the box and open its address in a browser. The user is `admin`, the password is `web_password`.
4. Press **Place the strip** and follow the questions on the drawing.

![Placing the strip: the box lights a piece, you show where it is](images/placing.png)

Later versions go [over Wi-Fi](firmware.md#update-over-wi-fi).
