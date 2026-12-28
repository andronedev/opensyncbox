# Hardware

Label of the unit used: 6204000102, RGBIC, 300 lm, 12 V DC, 1.5 A, 18 W maximum, 2.4 GHz Wi-Fi.

"Seen" means read or measured on a 6204000102. "Reported" comes from the projects in [sources.md](sources.md).

![Both sides of the board](images/board.png)

## Signal path

HDMI in → GSV2002 → HDMI out, plus a copy → MX9291 (analog RGB) → ESP32 (16 x 16 picture) → SPI → CBU → LED strip

| Part | Role | Basis |
|---|---|---|
| GSV2002 (3U1) | HDMI 2.0 passthrough and copy | marking seen, role reported |
| MX9291 (4U1, back) | HDMI to analog RGB | marking seen, role reported |
| ESP32-D0WD-V3 (5U3), 4 MB flash (5U1) | Samples the picture, sends it over SPI | marking seen, role reported |
| Tuya CBU, BK7231N (6U3) | Wi-Fi, cloud, strip driver | marking and boot log seen |
| Authentication circuit, header 5J2 | The stock ESP32 firmware refuses to start without it | reported. 5U4 is a candidate, unconfirmed |
| 3U8 | Empty here. Holds an HK32 microcontroller on the BK7238 version, which reports the input format and HDR mode | seen empty, role reported |

The MX9291 also holds a small processor with its own firmware, reachable over I2C for updates (reported). No way to read it is known.

## Board versions

| | 6204000100 | 6204000102 (this project) | 3225765 / 6208000100 |
|---|---|---|---|
| Wi-Fi module | CBU, BK7231N | CBU, BK7231N | T1-U, BK7238 |
| HDMI to analog | CS5210 | MX9291 | MX9291 |
| 3U8 | Empty | Empty | HK32 |
| Strip enable | P8 | P8 expected | P24 |

Only the 6204000102 column was seen on a real board, except its strip enable pin. The frame format is also unconfirmed there.

With 3U8 empty, the open ESP32 firmware may not detect HDR by itself. It has a manual setting (`hdr_mode`).

## CBU pins (reported)

| BK pin | CBU pad | Use |
|---|---|---|
| P14 | 1 | SPI clock from the ESP32 |
| P16 | 2 | SPI data from the ESP32 (MOSI) |
| P15 | 21 | SPI chip select |
| P17 | 20 | SPI MISO, not needed |
| P0 | 7 | Strip data, inverted by a NOR gate |
| P8 | 8 | Strip enable, low = on |
| P23 | 5 | Microphone `6U2` (analog input 3, also seen in the stock firmware) |
| P10 / P11 | 15 / 16 | UART1: log and flashing |

Button `6S2`, next to the CBU, resets the CBU (seen). `5S1` is GPIO0 of the ESP32: held at power-up, it starts the flashing mode (seen).

## ESP32 pins (reported)

| GPIO | Use |
|---|---|
| 35, 32, 33 | Red, green, blue (ADC1) |
| 39, 34 | HSync, VSync |
| 4, 5, 27 | SPI clock, chip select, data to the Wi-Fi module |
| 22 | Reset of the HDMI section, active low |
| 23, 19 | Authentication circuit, stock firmware only |
| 1, 3 | UART0 on header 5J1: log and flashing |

## Picture frames from the stock ESP32 firmware (reported)

- 768 bytes per chip-select burst: 16 x 16 cells, row by row from the top left, R G B.
- SPI at 1 MHz, mode 1, the ESP32 is master. About 10 frames per second.
- Column 0 is dimmer than it should be and column 15 is junk: sample at least one cell in from the edge.
- Short packets starting with `7E` arrive between frames and can be ignored.

## Strip (reported)

WS2811, 12 V, 84 LEDs driven in groups of 3: 28 zones, 7 left, 14 top, 7 right. Colour order is reported as B R G by one project and G R B by another: measure it.

The manual gives 2.6 m for a 65 inch TV. Seen from the back of the TV, the strip starts at the bottom left, goes up, across and down the right side.

The strip connector looks like USB-A but carries **12 V**. Never plug a USB device into it.
