# Firmware

> [!WARNING]
> Both firmwares build and pass every check that needs no hardware. Neither has run on a box yet.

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
| `firmware/esp32` | C | [matiserv's firmware](https://github.com/matiserv/action-hdmi-sync-box) at a fixed commit, plus one patch |
| `simulator` | JavaScript | A TV on screen, driven by the same Rust code |

The core has no hardware access, no memory allocation and no `unsafe` code. The strip has its own task, so it does not wait for Wi-Fi.

The patch turns off the HDR conversion of the ESP32, so that all colour work happens once, in tested code.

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
| Colour order | BRG | Change it if red, green and blue are swapped |
| Wall correction | 100 % each | Lower the colour the wall adds |

### HDR

On the 6204000102 nothing tells the ESP32 whether the picture is HDR. The core guesses HDR10 from the picture: it needs about 15 seconds of bright scenes, and a dull ordinary film can fool it. HLG is never guessed. Set the mode by hand if colours look wrong.

## Not there yet

- Ambient light when the TV is off
- Sending colours to other lamps. The packets are built and tested, not connected
- Receiving colours from a PC
- Alerts in Home Assistant
