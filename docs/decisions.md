# Decisions

## Open

**Base for the CBU.** OpenBeken already drives this strip. ESPHome is what the open ESP32 firmware talks to, but its component targets the BK7238 and has to be ported to the BK7231N.

**ESP32 firmware.** An MIT-licensed replacement exists. It sends 48 x 27 cells at 60 frames per second instead of 16 x 16 at about 10, and removes the last closed firmware with a radio. It was tested on the BK7238 version only.

## Taken

| Date | Decision | Reason |
|---|---|---|
| 2026-12-28 | Keep the CBU and reflash it | No soldering |
| 2026-12-28 | Start with OpenBeken (under review) | Active, web page, MQTT, over-the-air updates, and a working strip driver for this box |
| 2026-12-28 | Not AmbiHack as is | Needs an ESP32-S3 soldered in place of the CBU |
| 2026-12-28 | Keep Wi-Fi, on a network without Internet | Updates and Home Assistant without Internet access |
| 2026-12-28 | Pinned OpenBeken plus patches, not a fork | Small, readable changes that are easy to move to a newer version |
| 2026-12-28 | Back up the ESP32 before writing to it | Only way back to the stock firmware |
