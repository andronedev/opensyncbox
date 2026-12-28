# Privacy

Aim: the manufacturer receives nothing from the box.

| Part | Risk after the new firmware | Answer |
|---|---|---|
| CBU | Tuya application erased. Beken's closed radio libraries remain in the SDK | Network without Internet access |
| ESP32 | Chip has a radio, no antenna seen on the board. No Wi-Fi, Bluetooth or IP code found in the stock firmware | Replace it with [open firmware](sources.md) whose source starts neither Wi-Fi nor Bluetooth |
| Authentication chip | Unknown | No known radio |
| GSV2002, MX9291 | Closed, the MX9291 has its own processor. No known radio | Network without Internet access |

## Microphone

The board carries what looks like a microphone: `6U2`, a metal can with a small hole, between the strip port and `HDMI OUT`.

- The stock CBU firmware contains a `MIC_MAIN_TASK` and music mode messages.
- Other projects report it on CBU pin P23, so it is wired to the chip that talks to the cloud.
- The [official manual](https://docs.calex.eu/man/6204000100.pdf), which covers the 6204000102, does not mention it.
- Nothing found so far shows that sound leaves the box. This was not measured.

The normal firmware will contain no microphone code.

## Network

Put the box on a separate Wi-Fi network with no route to the Internet, and open only what Home Assistant needs. Sync itself needs no network.

Before trusting it:

1. Erase the old settings area, so the Wi-Fi password and Tuya keys are gone.
2. Capture the box's traffic on the gateway and list every destination it tries.
3. Scan for unknown Wi-Fi and Bluetooth transmitters with the box on, then off.

The ESP32 result comes from a search of the text in the backup, not from a full disassembly.

Software checks lower the risk but do not prove absence. Only removing or never powering a radio chip does.
