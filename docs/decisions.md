# Decisions

| Date | Decision | Reason |
|---|---|---|
| 2026-12-28 | Keep the CBU and reflash it | No soldering |
| 2026-12-28 | ESPHome for the CBU, not OpenBeken | The open ESP32 firmware already has an ESPHome receiver on a close chip, the SPI driver covers both, and the licence is clear. OpenBeken stays the fallback |
| 2026-12-28 | Not AmbiHack as is | Needs an ESP32-S3 soldered in place of the CBU |
| 2026-12-28 | Keep Wi-Fi, on a network without Internet | Updates and Home Assistant without Internet access |
| 2026-12-28 | matiserv's ESP32 firmware, built from source | 48 x 27 cells at 60 frames per second instead of 16 x 16 at about 10, and no closed firmware on a chip with a radio |
| 2026-12-28 | Our own GSV2002 driver in the open ESP32 firmware | This board has no `3U8` to [set up the HDMI chip](firmware.md#hdmi-chip-set-up), and no driver with a usable licence was found |
| 2026-12-28 | Pinned upstream plus a patch, not a fork | Small, readable changes that are easy to move to a newer version |
| 2026-12-28 | Picture code in Rust | Tested on a computer, and the simulator runs exactly what the box runs |
| 2026-12-28 | No microphone code | See [Privacy](privacy.md#microphone) |
| 2026-12-28 | Back up the ESP32 before writing to it | Only way back to the stock firmware |
| 2026-12-29 | The core decides what the strip shows. The light, the Sync switch and the page only read and write its settings | One place to look, so they cannot contradict each other, and the simulator runs the same rules |
| 2026-12-29 | DDP for colours from the network | One small packet for the whole strip, and existing software sends it |
| 2026-12-29 | `live_colours` needs a list of senders | DDP has no password |
| 2026-12-29 | Network packets read by the strip task | The main loop can be busy with Home Assistant for longer than a frame |
