# OpenSyncBox

Local, cloud-free firmware for the Eurodomest / LSC "Smart HDMI Sync Box" sold by Action.

![Both sides of the board with the main parts marked](docs/images/board.png)

The box reads the picture passing through its HDMI port and lights a strip behind the TV. As sold, it needs the Tuya app and cloud, and its zones only fit large TVs. With OpenSyncBox:

- **No Tuya code, no account, no cloud.** Sync works with no network at all
- **Any TV size.** The box lights a piece of the strip, you click where it is on the drawing. Three or four sides, and strips that stop before the corner
- **The picture stays intact:** 4K60, HDR10 and sound go through to the TV
- **No soldering.** The original chips stay and get new firmware, and later versions go over Wi-Fi
- A page in French and English that loads nothing from the Internet, and Home Assistant as an option
- **A lamp too:** a plain colour with the TV off, or colours sent by your computer

## How it works

![The path of the picture through the box, and who wrote each part](docs/images/overview.svg)

The TV gets its picture straight from the HDMI chip. Next to that, the box reduces a copy to 48 x 27 colours and turns its edges into light.

| In this repository | What it is |
|---|---|
| [`firmware/rust`](firmware/rust) | Zones, HDR, side bars, fades and strip signal, in Rust |
| [`firmware/esphome`](firmware/esphome) | The Wi-Fi module: ESPHome configuration and our component |
| [`firmware/web`](firmware/web) | The page of the box |
| [`firmware/esp32`](firmware/esp32) | Our HDMI chip driver, and patches for [matiserv's ESP32 firmware](https://github.com/matiserv/action-hdmi-sync-box), which is downloaded at build time |
| [`simulator`](simulator) | A TV on screen, driven by the same Rust code |
| [`docs`](docs) | Guides, hardware notes and test log |

## Status

**It works and has been fairly stable so far. Testing is still going on**, on one 6204000102 with one Fire TV Stick, one soundbar and one TV.

| Works | Still to test |
|---|---|
| 4K60 and HDR10 to the TV, with sound | Films at 24 Hz |
| Strip that follows the picture | The latest black bar fix on a 50 Hz film (fine at 60 Hz) |
| Placing the strip and settings from the page | A protected 4K film |
| Updates of both chips over Wi-Fi | Accuracy of the colours |
| | Going back to the stock firmware |
| | Plain colour, colours from the network and the picture sensors (tested on a computer only) |
| | What the box sends while it starts (nothing left its network in 5 minutes of use) |

> [!IMPORTANT]
> The box contains a microphone (8 on the picture above) that its manual does not mention. We found no sign that the stock firmware sends sound, and ours does not use it. See [Privacy](docs/privacy.md#microphone).
>
> The Wi-Fi module also needs closed libraries from its maker. We [checked what they can send](docs/radio-audit.md) and found nothing meant for the manufacturer.

## Compatible boxes

| Model | HDMI to analog chip | Wi-Fi module | State |
|---|---|---|---|
| 6204000102 | MX9291 | BK7231N (CBU) | Both firmwares backed up, used for development |
| 6204000100 | CS5210 | BK7231N (CBU) | Untested here |
| 3225765 (article number) | MX9291 | BK7238 (T1-U) | Not a target: see [action-hdmi-sync-box](https://github.com/matiserv/action-hdmi-sync-box) |

The model is printed under the case. All three share the board reference `A4E32MGS02KR`, so check the Wi-Fi module too: firmware for one chip can brick the other.

## The page of the box

![The page of the box: a drawing of the TV with the light of the strip, live](docs/images/page.png)

The TV in the drawing shows the light of the strip, live. To place the strip, the box lights a piece and you show where it is:

![Placing the strip: the box lights a piece, you show where it is](docs/images/placing.png)

## Install

You need a Raspberry Pi and three wires, once. The [installation guide](docs/install.md) has photos of both connections and every command.

## Documentation

- [Install](docs/install.md): wiring photos and commands, step by step
- [Firmware](docs/firmware.md): how it works, build, settings, simulator
- [Hardware](docs/hardware.md): chips, pins and picture format
- [Serial access](docs/serial-access.md): wiring without soldering, backup
- [Privacy](docs/privacy.md): what could still reach the Internet
- [Decisions](docs/decisions.md): choices made and options rejected
- [Test log](docs/test-log.md): what was tried and what it showed
- [Sources](docs/sources.md): the work this builds on

## Licence

Our own code and documentation are under the [MIT licence](LICENSE). Compiled firmware also contains ESPHome (GPLv3) and Beken's closed radio libraries, so none is distributed here. See [Sources](docs/sources.md).

This project is not affiliated with Eurodomest, Action, Electro Cirkel or Tuya. You modify your device at your own risk.
