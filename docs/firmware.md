# Firmware

> [!WARNING]
> Both firmwares run on one 6204000102, with one Fire TV Stick, one soundbar and one TV. 4K60, HDR and sound pass, and the strip follows the picture. The accuracy of the colours has not been checked yet.

## How it works

```
HDMI -> MX9291 -> ESP32 -> SPI -> Wi-Fi module -> strip
                  48 x 27 colours,     zones, light,
                  60 times a second    fades, Wi-Fi
```

| Part | Language | Role |
|---|---|---|
| `firmware/rust/core` | Rust | Checks frames, finds HDR and black bars, computes the colour of each zone, encodes the strip signal |
| `firmware/rust/ffi` | Rust | C interface of the core |
| `firmware/esphome` | C++, Python | Pins, SPI, Wi-Fi, web page, Home Assistant |
| `firmware/web` | JavaScript | The page of the box |
| `firmware/esp32` | C | [matiserv's firmware](https://github.com/matiserv/action-hdmi-sync-box) at a fixed commit, plus one patch |
| `simulator` | JavaScript | A TV on screen, driven by the same Rust code |

The core has no hardware access, no memory allocation and no `unsafe` code. The strip has its own task, so it does not wait for Wi-Fi.

The patch turns off the HDR conversion of the ESP32, so that all colour work happens once, in tested code.

## HDMI chip set-up

The GSV2002 needs to be configured over I2C at power-up. Who does it depends on the board:

| Board | Set up by | `hdmi_firmware_type` in the stock ESP32 settings |
|---|---|---|
| 3225765, with `3U8` fitted | `3U8`, a separate processor | 0 |
| 6204000102, `3U8` empty | the ESP32, on GPIO25 (SDA) and GPIO26 (SCL) | 1 |

matiserv's firmware was written for the first board. We add our own driver, in [`firmware/esp32/gsv2002`](../firmware/esp32/gsv2002). It takes over when `3U8` stays silent for a second and the chip answers on I2C, so the same firmware suits both boards.

| Task | What the driver does |
|---|---|
| Source | Shows it a copy of the TV's EDID, without the HDMI 2.1 link rates the chip cannot carry |
| TV | Gets the picture unchanged, with its audio and HDR information |
| Capture | Gets RGB. Above 169 MHz (4K), the chip scales it down first |
| HDR | Reads SDR, HDR10, HDR10+, Dolby Vision or HLG and passes it on with the picture |
| HDCP | The chip encrypts both outputs when the source is encrypted. They stay black until this works. The source may use HDCP 2.2 only when the TV knows it, otherwise 1.4 |

The driver also gives the share of each line that holds picture, which changes with the refresh rate, and the converters are read as video levels, black at 16 and white at 235. The ESP32 needs both to find black bars: it drops those at the top and bottom, and the Wi-Fi module those on the sides.

`hdmi log` on the console lists format changes, and `hdmi reset` restarts the chip.

The register values come from watching the stock firmware talk to the chip. The code is our own.

## Build

Needs [uv](https://docs.astral.sh/uv/) and [rustup](https://rustup.rs). Everything else goes in `build/`, about 3 GB.

```sh
firmware/setup.sh
cp firmware/esphome/secrets.example.yaml firmware/esphome/secrets.yaml   # then edit it
firmware/build.sh        # Wi-Fi module
firmware/esp32/build.sh  # ESP32
firmware/check.sh        # every check without hardware
```

Compiled firmware contains your Wi-Fi password. Do not share it.

## The page of the box

Open the address of the box in a browser. The user is `admin` and the password is `web_password` from `secrets.yaml`. The page is in French and English.

The TV in the drawing shows the strip as it is right now. **Place the strip** sets the zones without counting them: the box lights one piece, and you show on the drawing where it is. It handles a strip on three or four sides, one that stops before a corner, and one that is too long.

The page talks to the box only, and its security policy makes the browser refuse any other address. Without `web_page` in the configuration, ESPHome shows its own page, which loads its icons from the Internet.

To work on it, in front of a make-believe box that runs the real core:

```sh
simulator/build.sh
node firmware/web/serve.js   # http://localhost:8090
```

## Update over Wi-Fi

Only the first installation needs wires. After that, for the Wi-Fi module:

```sh
PLATFORMIO_CORE_DIR=build/pio build/venv/bin/esphome upload --device ADDRESS firmware/esphome/opensyncbox.yaml
```

The ESP32 keeps its radio off. Its updates go through the Wi-Fi module and the SPI link, on the port set by `esp32_console`:

```sh
export SYNCBOX_CONSOLE_PASSWORD='the password set under esp32_console'
python3 build/esp32-source/esp32/esp32_upload.py tcp://ADDRESS:2323 build/opensyncbox-esp32.bin
```

If the new ESP32 firmware cannot reach the Wi-Fi module within two minutes, it goes back to the previous one by itself.

The same port gives the ESP32 console. The password crosses the network in clear text, so keep the box on a network you trust, or remove `esp32_console` between updates.

## Simulator

```sh
simulator/build.sh
python3 -m http.server -d simulator 8080
```

Open http://localhost:8080. It plays moving scenes or your own video file, in SDR or HDR10, with black bars or damaged frames.

## Settings

All of them are on the box's web page and in Home Assistant, and survive a restart.

| Setting | Default | Note |
|---|---|---|
| Mode | Film | Film is smooth, Game is quick, Night is slow and dim |
| HDR | Automatic | See below |
| Zones left, top, right, bottom | 6, 12, 6, 0 | The rest of the strip stays dark |
| Start corner, clockwise | Bottom right, no | Seen from the front, strip installed as in the manual |
| Dark zones before the first | 0 | If the strip starts away from the corner |
| Gap before and after the strip | 0 % each | Bare part of the first and last sides, for a strip that stops before the corner |
| Colour order | BRG | Change it if red, green and blue are swapped |
| Wall correction | 100 % each | Lower the colour the wall adds |

### HDR

With the open ESP32 firmware, the HDMI chip reports the type of picture. With the stock one nothing does, so the core guesses HDR10 from the picture: it needs about 15 seconds of bright scenes, and a dull ordinary film can fool it. HLG is never guessed. Set the type by hand if colours look wrong.

## Not there yet

- Ambient light when the TV is off
- Sending colours to other lamps. The packets are built and tested, not connected
- Receiving colours from a PC
- Alerts in Home Assistant
