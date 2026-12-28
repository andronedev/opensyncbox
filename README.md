# OpenSyncBox

Local, cloud-free firmware for the Eurodomest / LSC "Smart HDMI Sync Box" sold by Action.

> [!WARNING]
> Early work. The open ESP32 firmware runs on a 6204000102 and passes a picture, but 4K and HDR have not been tried on a TV. The new firmware for the Wi-Fi module builds and passes its tests, but it has not run on a box yet.

The box reads the picture passing through its HDMI port and lights a strip behind the TV. As sold, it needs the Tuya app and cloud, and its zones only fit large TVs.

> [!IMPORTANT]
> The box contains a microphone that its manual does not mention. We found no sign that the stock firmware sends sound, and ours will not use it. See [Privacy](docs/privacy.md#microphone).

![Both sides of the board with the main parts marked](docs/images/board.png)

## Goals

- No Tuya code, account or cloud
- Zones that fit any TV size, with the extra LEDs switched off
- Sync that works with no network at all, Home Assistant as an option
- No soldering: the original Wi-Fi module stays and gets new firmware

The picture is processed by Rust code that also runs in a [simulator](docs/firmware.md#simulator), with ESPHome around it on the Wi-Fi module.

## Compatible boxes

| Model | HDMI to analog chip | Wi-Fi module | State |
|---|---|---|---|
| 6204000102 | MX9291 | BK7231N (CBU) | Both firmwares backed up, used for development |
| 6204000100 | CS5210 | BK7231N (CBU) | Untested here |
| 3225765 (article number) | MX9291 | BK7238 (T1-U) | Not a target: see [action-hdmi-sync-box](https://github.com/matiserv/action-hdmi-sync-box) |

The model is printed under the case. All three share the board reference `A4E32MGS02KR`, so check the Wi-Fi module too: firmware for one chip can brick the other.

## Documentation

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
