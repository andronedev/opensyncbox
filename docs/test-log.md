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
| Soundbar between the box and the TV | Picture, HDR and HDCP 2.2 unchanged. The stick lists Dolby Atmos |
| Not tested | A protected 4K film |

### OpenSyncBox on the Wi-Fi module

| Test | Result |
|---|---|
| First installation over the wires (`6J2`) | Complete in 121 seconds. One earlier attempt stopped at 32 % when the chip went silent, and a second attempt recovered it |
| Start and Wi-Fi | On the network 4 seconds after the installation. The page asks for its password |
| Update over Wi-Fi | 9 to 13 seconds, done three times |
| Frames from the ESP32 | 50 per second in 1080p50 HDR10, 60 per second in 4K60 HDR10 |
| Strip | Lights up and follows the picture, in 1080p. Colours and zones still to be set |
| Page of the box | Loads and answers in about 25 ms through the network. Refused without the password (401) and from another site (403). The browser contacts the box only |
| ESP32 console and update through the Wi-Fi module | Both work. The new ESP32 firmware confirmed itself after its restart |
| 4K, first build | The capture side stayed dark while the TV had its picture |
| Cause | Register `1282` was always set to use measured timing, but those values are only written for formats without a known VIC. The stock firmware uses the built-in timing for the others |
| 4K, after the fix | 1080p at 59.93 Hz on the capture side, 12 empty cells out of 3888 |
| Not tested | The ESP32 going back to its previous firmware after a bad update, colour accuracy, zones on a TV, a network capture, going back to the stock firmware |

The Raspberry Pi reported undervoltage during the reads. Use a solid supply before writing.

### A wide film at 4K50 HDR

| Test | Result |
|---|---|
| Before | Right side dark: the ESP32 used the blanking of 60 Hz. Top and bottom dark: black bars arrived at code 16, not 0, and were taken for picture |
| Both corrections, set by hand on the running box | Full width read. Bars found: 148 lines at the top and at the bottom. All four sides light up |
| Final firmware on both chips, over Wi-Fi | Confirmed by the ESP32, settings kept, 0 rejected frames |
| Final firmware at 4K60 HDR10 | Full width read, about 60 frames per second |
| Final firmware, same film at 59.94 Hz | Full width read, bars found: 147 lines at the top, 148 at the bottom |
| Not tested | The final firmware at 50 and 24 Hz |

### Traffic of the box

`tools/watch_traffic.py` on the gateway, 2026-12-29, 300 seconds with a film playing.

| Test | Result |
|---|---|
| Packets towards an address outside the network of the box | 0 |
| Names asked over DNS | None |
| What was sent | Answers to our own requests, on ports 80 and 2323, and one ARP frame |
| Not covered | Start-up |

Frames received from the box by the Wi-Fi card of the gateway, read every minute during the same night, from 03:09 to 08:00. This counts every frame, also those that go no further than the gateway, but not their content.

| Measure | Result |
|---|---|
| Frames | 16,839 in 291 minutes, 57 to 63 per minute |
| Size | 34 bytes, the size of an empty frame, in 290 of the 291 minutes |
| The other minute | 556 bytes more, when we opened the page of the box ourselves |
| Reconnections | 0 |
| Not covered | Start-up, and frames sent to another device or on another channel |

## 2026-12-29, light, network colours and sensors, without a box

| Test | Result |
|---|---|
| Core on a computer | All tests pass, 38 of them new: light, network packets, frozen picture, edge colours and brightness |
| Core in an emulated ARM processor, inside the compiled firmware | Identical to the computer for 120 updates, a plain colour and network packets included. Deepest stack 644 bytes |
| Firmware for the CBU | Compiles with and without `live_colours` |
| Memory, before | RAM 43,536 bytes, flash 763,888 bytes |
| Memory, after | RAM 45,508 bytes, flash 783,876 bytes. `live_colours` adds 40 and about 1,000 bytes |
| Light and Sync switch, with the light code of ESPHome, on a computer | They agree after each of about 40 commands from Home Assistant, the switch and the page |
| Network receiver, on a computer | Takes an allowed sender, refuses another one, a packet too long and an empty one |
| Page in front of the make-believe box | Shows and changes the plain colour |
| Not tested | Everything on the box: fades and delay as seen on the strip, network packets over Wi-Fi, the noise of the real capture for Picture frozen, Home Assistant itself |
