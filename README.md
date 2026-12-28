# OpenSyncBox

Local, cloud-free firmware for the Eurodomest / LSC "Smart HDMI Sync Box" sold by Action.

> [!WARNING]
> Early work. The original firmware of both programmable chips can be read and backed up, but nothing here has been written to a box yet. There is no firmware to install.

The box reads the picture passing through its HDMI port and lights a strip behind the TV. As sold, it needs the Tuya app and cloud, and its zones only fit large TVs.

> [!IMPORTANT]
> The box contains a microphone that its manual does not mention. We found no sign that the stock firmware sends sound, and ours will not use it. See [Privacy](docs/privacy.md#microphone).

![Both sides of the board with the main parts marked](docs/images/board.png)

## Goals

- No Tuya code, account or cloud
- Zones that fit any TV size, with the extra LEDs switched off
- Sync that works with no network at all, Home Assistant as an option
- No soldering: the original Wi-Fi module stays and gets new firmware

The base for the Wi-Fi module is still being chosen between OpenBeken and ESPHome: see [Decisions](docs/decisions.md).

## Compatible boxes

| Model | HDMI to analog chip | Wi-Fi module | State |
|---|---|---|---|
| 6204000102 | MX9291 | BK7231N (CBU) | Both firmwares backed up, used for development |
| 6204000100 | CS5210 | BK7231N (CBU) | Untested here |
| 3225765 (article number) | MX9291 | BK7238 (T1-U) | Not a target: see [action-hdmi-sync-box](https://github.com/matiserv/action-hdmi-sync-box) |

The model is printed under the case. All three share the board reference `A4E32MGS02KR`, so check the Wi-Fi module too: firmware for one chip can brick the other.

## Documentation

- [Hardware](docs/hardware.md): chips, pins and picture format
- [Serial access](docs/serial-access.md): wiring without soldering, backup
- [Privacy](docs/privacy.md): what could still reach the Internet
- [Decisions](docs/decisions.md): choices made and options rejected
- [Test log](docs/test-log.md): what was tried and what it showed
- [Sources](docs/sources.md): the work this builds on

## Licence

Our own code and documentation are under the [MIT licence](LICENSE). OpenBeken and its SDK declare no licence, so no compiled firmware is distributed here.

This project is not affiliated with Eurodomest, Action, Electro Cirkel or Tuya. You modify your device at your own risk.
