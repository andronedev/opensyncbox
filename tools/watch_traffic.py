"""Lists everything a device sends, without changing anything on the network.

Run it as root on the Linux machine that carries the Wi-Fi of the box:
    python3 watch_traffic.py INTERFACE ADDRESS SECONDS

Prints each destination, protocol and port with a packet count, and the names asked over DNS. No content is kept.
"""
import collections
import ipaddress
import socket
import struct
import sys
import time

ALL_PROTOCOLS = 0x0003
LOCAL_GROUPS = [ipaddress.ip_network(n) for n in ("224.0.0.0/4", "255.255.255.255/32")]
PROTOCOLS = {1: "ICMP", 2: "IGMP", 6: "TCP", 17: "UDP"}


def dns_name(data):
    labels, at = [], 12
    while at < len(data) and 0 < data[at] < 64:
        labels.append(data[at + 1:at + 1 + data[at]].decode("ascii", "replace"))
        at += 1 + data[at]
    return ".".join(labels)


def main(interface, address, seconds):
    box = socket.inet_aton(address)
    listener = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(ALL_PROTOCOLS))
    listener.bind((interface, 0))
    listener.settimeout(1)
    network = ipaddress.ip_network(address + "/24", strict=False)
    seen, names, mac, others = collections.Counter(), collections.Counter(), None, collections.Counter()
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        try:
            frame = listener.recv(2048)
        except socket.timeout:
            continue
        kind = struct.unpack("!H", frame[12:14])[0]
        if kind == 0x0800 and frame[26:30] == box:
            mac = frame[6:12]
            header = 14 + (frame[14] & 15) * 4
            protocol, target = frame[23], socket.inet_ntoa(frame[30:34])
            ports = struct.unpack("!HH", frame[header:header + 4]) if protocol in (6, 17) else (0, 0)
            # Answers go to a random port of the caller, so the port of the box says more.
            port = f"from {ports[0]}" if ports[0] < 10000 and ports[1] >= 10000 else f"to {ports[1]}"
            seen[target, PROTOCOLS.get(protocol, str(protocol)), port if ports[1] else ""] += 1
            if protocol == 17 and ports[1] in (53, 5353):
                names[dns_name(frame[header + 8:])] += 1
        elif mac and frame[6:12] == mac:
            others[{0x0806: "ARP", 0x86DD: "IPv6"}.get(kind, hex(kind))] += 1

    outside = 0
    print(f"{address}, {seconds} s")
    for (target, protocol, port), count in seen.most_common():
        ip = ipaddress.ip_address(target)
        local = ip in network or any(ip in group for group in LOCAL_GROUPS)
        outside += 0 if local else count
        print(f"  {'local  ' if local else 'OUTSIDE'} {target:16} {protocol:5} {port:12} {count}")
    print("  other frames:", dict(others) or "none")
    print("  names asked:", dict(names) or "none")
    if not seen:
        print("Nothing heard from the box: wrong interface or address?")
    else:
        print(f"{outside} packets towards an address outside the network of the box")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]))
