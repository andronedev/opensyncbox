# Test log

## 2026-12-28, box 6204000102

| Test | Result |
|---|---|
| Boot log over `6J2` at 115200 baud | Readable |
| Stock firmware version | TuyaOS 3.11.12, compiled 25 June 2025 |
| Cloud | Connected to Tuya during the test (`mqtt_ping` answered) |
| SPI data from the ESP32 | Present (`Clear FIFO` lines). Format still to be checked |
| `6S2` | Resets the CBU |
| Two full flash reads | Identical, with six blocks retried in total |
| OpenBeken with the WS2811BB strip driver, built for the BK7231N | Compiles. Not flashed |
| `5S1` held at power-up | Starts the ESP32 flashing mode |
| ESP32 protection | No flash encryption, no secure boot, serial download allowed |
| ESP32 full read over `5J1` | Matches the MD5 computed by the chip |
| ESP32 stock firmware | `syncbox`, 5 November 2022, ESP-IDF 4.4.1. No Wi-Fi, Bluetooth, IP or web address strings found |

### New firmware, without a box

| Test | Result |
|---|---|
| CBU firmware | Builds. 69 % of flash, 16 % of RAM |
| ESP32 firmware | Builds. 382 KB |
| Rust tests | 34 passed: frames, zones, corners, colours, HDR, black bars, fades, loss of signal |
| CBU code from the final file, in an ARM emulator | 96 strip updates identical to the computer build, in SDR, HDR10 and HLG |
| Cost of a frame in the emulator | 135,000 instructions at most, 468 bytes of stack |
| Simulator | 3 tests passed. Same scene in SDR and HDR10: colours within 2 levels of 255 |
| Not tested | SPI reception, strip signal, Wi-Fi, web page, timing, picture capture by the ESP32 on this board |

### Open ESP32 firmware on the box

| Test | Result |
|---|---|
| Write at 115200 baud, then verify | Correct |
| Start | Correct, console answers |
| 4K60 source connected | No HSync or VSync, no picture data |
| Cause | The stock settings and firmware show that this ESP32 sets up the GSV2002. The open firmware does not |

### GSV2002 driver on the box

Source: a computer at 1440x900, 75 Hz. Screen: a VGA monitor behind an HDMI converter.

| Test | Result |
|---|---|
| Chip set up by our driver at power-up | Picture on the screen side and the capture side, 2 to 3 seconds after the start |
| Picture capture | 74.99 Hz, 941 lines, no late column |
| HDCP | 1.4 running on both outputs |
| Chip restarted four times | Picture back about 2 seconds later each time |
| Simulated chip: 1080p, 4K60 in HDR10, HDR10+, Dolby Vision and HLG, 4:2:0, HDCP, unplugging | Passed. A 4K60 bug was found and fixed this way, after the test on the box |
| Not tested | SPI reception by the CBU |

### Fire TV Stick through the box to a TV

Source: Fire TV Stick 4K Max, 2160p at 59.94 Hz. Screen: a 4K LG TV with HDR10 and HLG. The version of HDCP is what the Fire TV Stick reports.

| Test | Result |
|---|---|
| Picture and sound | Correct |
| HDR | The TV shows its HDR logo |
| HDCP, first build | 1.4, against 2.2 with the stick plugged straight into the same port |
| Cause | Bit 6 of register `00bd` limits the source to HDCP 1.4. The driver always set it. The stock firmware sets it only when the screen does not know HDCP 2.2 |
| HDCP, after the fix | 2.2, and the stick reports Ultra HD as available |
| Not tested | A protected 4K film, the picture read by the capture side, a soundbar in between |

The Raspberry Pi reported undervoltage during the reads. Use a solid supply before writing.
