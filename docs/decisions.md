# Decisions

| Date | Decision | Reason |
|---|---|---|
| 2026-12-28 | Keep the CBU and reflash it | No soldering |
| 2026-12-28 | Base on OpenBeken | Active, web page, MQTT, over-the-air updates, and a working strip driver for this box |
| 2026-12-28 | Not ESPHome | No SPI receive support for Beken chips found in LibreTiny |
| 2026-12-28 | Not AmbiHack as is | Needs an ESP32-S3 soldered in place of the CBU |
| 2026-12-28 | Keep Wi-Fi, on a network without Internet | Updates and Home Assistant without Internet access |
| 2026-12-28 | Pinned OpenBeken plus patches, not a fork | Small, readable changes that are easy to move to a newer version |
| 2026-12-28 | Leave the ESP32 firmware alone | It already does the picture capture; revisit if 10 frames per second is too slow |
