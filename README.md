# nqnt-syncbox

Local, cloud-free firmware for the Eurodomest / LSC "Smart HDMI Sync Box" sold by Action.

> [!WARNING]
> Early work. The original firmware can be read and backed up, but nothing here has been written to a box yet. There is no firmware to install.

The box reads the picture passing through its HDMI port and lights a strip behind the TV. As sold, it needs the Tuya app and cloud, and its zones only fit large TVs.

## Goals

- No Tuya code, account or cloud
- Zones that fit any TV size, with the extra LEDs switched off
- Sync that works with no network at all, Home Assistant as an option
- No soldering: the original Wi-Fi module stays and gets new firmware

The base is [OpenBeken](https://github.com/openshwprojects/OpenBK7231T_App), pinned to one version, with our changes on top.

## Compatible boxes

| Model | HDMI to analog chip | State |
|---|---|---|
| 6204000102 | MX9291 | Backed up, used for development |
| 6204000100 | CS5210 | Same board reference according to other projects, untested here |

The model is printed under the case. The board reads `A4E32MGS02KR_V5`.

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
