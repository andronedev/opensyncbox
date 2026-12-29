# The closed Wi-Fi libraries

The Wi-Fi module needs seven libraries that Beken only publishes compiled. This page says what they can do in our firmware, read from the final program on 2026-12-29.

**No path was found that sends data to the manufacturer.** This lowers the risk but is not a proof: see [Limits](#limits).

| Library | Role | Code in our firmware |
|---|---|---|
| `rwnx` | Drives the Wi-Fi radio | Yes |
| `supplicant` | Joins the network, holds the Wi-Fi password. Built from the public wpa_supplicant 2.9, with changes by Beken | Yes |
| `cal` | Tunes the radio | Yes |
| `rf_use`, `rf_test` | Shares the radio, radio tests | A few functions |
| `ble`, `uart_debug` | Bluetooth, factory commands | No Bluetooth stack, no factory command |

## Findings

| Question | Answer |
|---|---|
| Are they the public files? | Yes. All seven are identical to the [LibreTiny copy](https://github.com/libretiny-eu/framework-beken-bdk), version 3.0.78. We found no copy published by Beken itself to compare with |
| Can they open a connection? | No call or pointer to a socket, TCP, UDP or DNS function |
| Is an address hidden in the program? | None in readable form, except `127.0.0.1` |
| Can they send frames behind our back? | One function gives frames to the transmitter. We listed everything that leads to it |
| Which frames do they write themselves? | Search, join, leave, empty "still here" frames, and the settings of the link. See below |
| Can our application send a frame of its own making? | No. The SDK has functions for it, and nothing calls them |
| Can the radio test transmitter start? | No. Nothing sets the flag that starts it |

### Frames written by the closed code

| Frame | What it carries |
|---|---|
| Search for networks | The network name when it looks for that one, the address of the box |
| Join: authentication, association | Network name, supported speeds and security |
| Four messages that prove the password | Random numbers and a signature. The password itself is not copied into them |
| Empty frame | Nothing: addresses only |
| Action | Settings for grouped packets, or a change of channel |
| Leave | A reason code |
| Beacon | Only when the box opens its own `OpenSyncBox` network |

Anybody in radio range can see the network name and the address of the box, as with any Wi-Fi device.

## The Wi-Fi password in the journal

`supplicant` writes this line at each connection, with the real password:

```
PSKC: ssid %s, passphrase %s
```

**It goes nowhere in OpenSyncBox**: `baud_rate: 0` in [`opensyncbox.yaml`](../firmware/esphome/opensyncbox.yaml) turns the journal of the SDK into a function that does nothing. With the serial log on, the password could come out on the pins of the module. Other firmware for these chips may have the same problem.

## Check it yourself

```sh
python3 tools/audit_firmware.py
```

It repeats these checks on the compiled firmware in a few seconds, and `firmware/check.sh` runs it too. It was tried on five sabotaged copies: a socket opened by closed code, an extra frame, a second function on the transmitter, a cloud address and a talking journal. It refused all five.

## Limits

- The functions that send frames were read one by one. The other closed functions were only searched for calls, pointers, text and writes to the radio.
- Pointers computed while the program runs cannot be followed. Neither can code hidden on purpose.
- The radio has its own hardware, which answers some frames by itself. It cannot be read.
- This is about what the box sends. It is not a search for flaws that somebody nearby could use against it.

So keep the box on a network [without Internet access](privacy.md#network), and [watch its traffic](privacy.md#the-closed-parts-we-keep).
