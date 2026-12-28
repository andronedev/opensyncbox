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

The Raspberry Pi reported undervoltage during the reads. Use a solid supply before writing.
