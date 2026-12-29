# Privacy

Aim: the manufacturer receives nothing from the box.

| Part | Risk after the new firmware | Answer |
|---|---|---|
| CBU | Tuya application erased. Beken's closed radio libraries remain in the SDK | Network without Internet access |
| ESP32 | Chip has a radio, no antenna seen on the board. No Wi-Fi, Bluetooth or IP code found in the stock firmware | Replace it with [open firmware](sources.md) whose source starts neither Wi-Fi nor Bluetooth |
| Authentication chip | Unknown | No known radio |
| GSV2002, MX9291 | Closed, the MX9291 has its own processor. No known radio | Network without Internet access |

## Microphone

**The box contains a microphone that its manual does not mention.** It is `6U2`, a small metal can with a hole, between the strip port and `HDMI OUT`. It is wired to the CBU, the chip that talks to the cloud. The [official manual](https://docs.calex.eu/man/6204000100.pdf), which covers the 6204000102, lists Wi-Fi, Bluetooth and voice assistants, but no microphone. The case has no visible hole for it.

Nothing found suggests that the stock firmware records or sends sound. We read the code of one backup (TuyaOS 3.11.12, compiled 25 June 2025, box 6204000102):

| Question | What the code does |
|---|---|
| What is read | 128 samples at a time from analog input 3 (P23), in a buffer that is reused |
| What is kept | The strongest of 64 frequency levels, reduced to a number from 0 to about 14 |
| What it is used for | Music mode effects on the strip |
| When it runs | All the time in music mode while the strip is on. Paused in other modes, apart from a short moment at start-up |
| Who can read it | Only the converter driver touches the hardware. Besides the microphone task, only temperature and radio calibration open it. The driver functions compared are identical to those of the public Beken SDK |
| What is sent to Tuya | Settings such as mode, brightness, sensitivity and colours. No path from the sound samples or the level to the network code was found |

### Limits

- This is a reading of the code, not a capture of the traffic. Calls made through pointers were only partly followed.
- 778 functions, radio code included, match the Beken SDK byte for byte once addresses are ignored. The rest of the closed radio code was not reviewed line by line.
- The firmware can ask Tuya for a silent update, so a later version could behave differently. The hardware would allow it to send sound.
- The firmware can also upload its own logs and report Wi-Fi details such as network name and signal.

### Our choice

The normal OpenSyncBox firmware contains no microphone or audio code, and never sets up the microphone pin. The converter driver of the SDK is still there: radio calibration uses it. Until it is installed, keep the box off the Internet.

## What the new firmware contains

A search of both compiled files on 2026-12-28 found no web address, no host name and no IP address except `127.0.0.1`. The web page is served by the box itself, without loading anything from the Internet. This is a text search, not a traffic capture.

## The closed parts we keep

Checked on 2026-12-29:

| Part | Finding | What it does not prove |
|---|---|---|
| Bootloader of the CBU | The 59,932 bytes in the backup are identical to [Beken's public copy](https://github.com/openshwprojects/OpenBK7231N). No text about Wi-Fi, addresses or Tuya in the readable version. Our updates never write to it | Its code was not read line by line |
| Beken Wi-Fi libraries | None of the seven opens a connection. Every function that sends a frame was found and read: only what joining and keeping a Wi-Fi link needs. [Details](radio-audit.md) | Pointers computed while running cannot be followed |
| GSV2002, MX9291 | No sign of a radio in the descriptions found | Their full data sheets could not be read, nor the program inside the MX9291 |

So the network remains the real protection, and a capture the real test:

```sh
sudo python3 tools/watch_traffic.py WIFI_INTERFACE BOX_ADDRESS 600
```

A first run of 5 minutes, with a film playing, [found nothing going out](test-log.md#traffic-of-the-box). Over nearly five hours of the same night, its access point only received empty frames from it, apart from its answer when we opened its page.

It runs on the Linux machine that carries the Wi-Fi of the box, changes nothing, and lists every destination. Restart the box during the capture to see its start-up too.

`python3 tools/audit_firmware.py` checks the compiled firmware again after each build.

## Network

Put the box on a separate Wi-Fi network with no route to the Internet, and open only what Home Assistant needs. Sync itself needs no network.

### Colours from the network

`live_colours` opens a UDP port, 4048 unless changed. It is not in the firmware unless you add it. DDP has no password, so the list of allowed senders is the only filter, and the address of a UDP packet can be forged by anyone on the same network. The worst they can do is choose the colours of the strip: the port never answers, and each packet is checked in Rust before use.

### Before trusting it

1. Erase the old settings area, so the Wi-Fi password and Tuya keys are gone.
2. Capture the box's traffic on the gateway with `tools/watch_traffic.py` and look at every destination it tries.
3. Scan for unknown Wi-Fi and Bluetooth transmitters with the box on, then off.

The ESP32 result comes from a search of the text in the backup, not from a full disassembly.

Software checks lower the risk but do not prove absence. Only removing or never powering a radio chip does.
