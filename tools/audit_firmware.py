"""Checks what the closed Beken libraries can do in the compiled CBU firmware.

Run it after firmware/build.sh:
    python3 tools/audit_firmware.py

It reads the final program, not the sources: calls, pointers in code and tables, and writes to the Wi-Fi hardware.
It fails when one of the findings of docs/radio-audit.md is no longer true. It cannot follow a pointer computed at run time.
"""
import bisect
import collections
import hashlib
import pathlib
import re
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
ELF = ROOT / "firmware/esphome/.esphome/build/opensyncbox/.pioenvs/opensyncbox/raw_firmware.elf"
PACKAGES = ROOT / "build/pio/packages"
TOOLS = PACKAGES / "toolchain-gccarmnoneeabi/bin"
LIBRARIES = PACKAGES / "framework-beken-bdk/beken378/lib"

# Same files as in github.com/libretiny-eu/framework-beken-bdk, version 3.0.78.
CLOSED = {
    "rwnx": "2d90af5763ba53551d5aac40407d364d9ed243950eceec0b675578c5f563b13b",
    "supplicant": "2729470946232519dc40e669b2297418584e15094e08a890ee78d8d77daf61ec",
    "cal": "5a112a9555cb49968e68916a884bca8a7b9bcc3fbfefc9c15f055d1975f5bc62",
    "rf_test": "16bf356558ab59d9b57afeab329e64b50f0f8fd6bc30e463b1e85f277c8055ac",
    "rf_use": "524fe1dcbb53de951f4a0c2161122a021c816de4d992583c43f8051f6b6cca89",
    "uart_debug": "fac7c5c27a8345639cbf88b5cd9006001e8cc3f1652376d38050548dbe17367a",
    "ble": "0f47184ce0c8338ddfb73024d94e220f7adc168014c5812c4af187c8dab6da97",
}

# The registers that give a list of frames to the transmitter, one per queue.
TRANSMIT_REGISTERS = range(0xC0008198, 0xC00081AC, 4)
TRANSMIT_FUNCTION = {"txl_frame_exchange_chain"}

FRAME_SENDERS = {
    "txl_frame_push": {
        "apm_send_action_csa_frame", "bam_send_air_action_frame", "evm_req_tx", "me_mgmt_tx", "mm_bcn_transmit",
        "scan_probe_req_tx", "sm_assoc_req_send", "sm_auth_send", "sm_build_deauthenticate", "sm_disconnect",
        "sm_frame_tx_cfm_handler", "sm_send_deauth_before_connect", "txl_frame_send_null_frame",
        "txl_frame_send_qosnull_frame",
    },
    "txl_cntrl_push_int": {"txl_frame_push", "vif_mgmt_send_postponed_frame"},
    "txl_cntrl_push": {"bmsg_tx_raw_handler", "rwm_raw_frame_with_cb", "txu_cntrl_push"},
    "fsocket_send": {"__l2_packet_send", "hostap_send_mlme", "wpa_driver_send_action"},
}
# Entry points that would let the application send a frame of its own making.
RAW_FRAME_ENTRIES = {"bk_wlan_send_80211_raw_frame", "bmsg_tx_raw_sender", "bmsg_tx_raw_cb_sender"}
TEST_TRANSMITTER = {"evm_via_mac_evt", "evm_via_mac_is_start", "evm_via_mac_continue"}
NETWORK = re.compile(r"^(lwip_|tcp_|udp_|raw_(new|send|bind)|dns_|netconn_|igmp_|mdns_)|AsyncClient|LwIPUDP|HTTPClient")
HOST = re.compile(r"https?://[^\s)]+|\b\d{1,3}(?:\.\d{1,3}){3}\b|\b[a-z0-9-]+\.(?:com|net|org|cn|io|cloud)\b")
KNOWN_HOSTS = {"127.0.0.1", "https://gcc.gnu.org/bugs/"}


def run(tool, *arguments):
    return subprocess.run([TOOLS / f"arm-none-eabi-{tool}", *arguments], check=True, capture_output=True, text=True).stdout


class Program:
    def __init__(self, path):
        self.data = path.read_bytes()
        table, = struct.unpack_from("<I", self.data, 32)
        count, = struct.unpack_from("<H", self.data, 48)
        headers = [struct.unpack_from("<10I", self.data, table + 40 * i) for i in range(count)]
        # Address, file offset and size of every section stored in the flash.
        self.sections = [(h[3], h[4], h[5]) for h in headers if h[1] == 1 and h[3]]
        self.names, self.variables = {}, []
        for line in run("nm", "-S", path).splitlines():
            field = line.split()
            if len(field) < 3:
                continue
            address, kind, name = int(field[0], 16), field[-2], field[-1]
            if kind in "tTwW":
                self.names[address & ~1] = name
            elif len(field) == 4 and kind in "dDrRbBvV":
                self.variables.append((address, int(field[1], 16), name))
        self.variables.sort()
        self.uses, self.pointers = collections.defaultdict(set), collections.defaultdict(set)
        self.writes, self.unresolved = collections.defaultdict(set), set()
        self.bodies = collections.defaultdict(list)
        self.read_code(run("objdump", "-d", path))
        self.read_tables()

    def word(self, address):
        for start, offset, size in self.sections:
            if start <= address <= start + size - 4:
                return struct.unpack_from("<I", self.data, offset + address - start)[0]
        return None

    def variable(self, address):
        i = bisect.bisect_right(self.variables, (address, 1 << 40, "")) - 1
        if i >= 0 and address < self.variables[i][0] + self.variables[i][1]:
            return self.variables[i][2]
        return None

    def note(self, user, value):
        if value is None:
            return
        if value & 1 and value & ~1 in self.names:
            self.uses[self.names[value & ~1]].add(user)
        elif self.variable(value):
            self.pointers[self.variable(value)].add(user)

    def read_tables(self):
        for address, size, name in self.variables:
            for at in range(address & ~3, address + size - 3, 4):
                value = self.word(at)
                if value and value & 1 and value & ~1 in self.names:
                    self.uses[self.names[value & ~1]].add("table " + name)

    def read_code(self, listing):
        """Finds calls and pointers, and follows constants through each function to know which address it writes."""
        function, known = None, {}
        for line in listing.splitlines():
            head = re.match(r"([0-9a-f]{8}) <(.+)>:", line)
            if head:
                function, known = head[2], {}
                self.names.setdefault(int(head[1], 16), function)
                continue
            field = line.split("\t")
            if function is None or len(field) < 3:
                continue
            operation = field[2].split(".")[0]
            text = "\t".join(field[3:])
            arguments = [a.strip() for a in re.split(r",(?![^\[]*\])", text.split(";")[0]) if a.strip()]
            self.bodies[function].append(operation)
            target = re.match(r"[0-9a-f]+ <([^+>]+)>", text)
            if operation.startswith("b") and target:
                if target[1] != function:
                    self.uses[target[1]].add(function)
            literal = re.search(r"; \(([0-9a-f]+) <", text)
            if operation == "ldr" and literal:
                known[arguments[0]] = self.word(int(literal[1], 16))
                self.note(function, known[arguments[0]])
            elif operation.startswith("str") and arguments:
                self.write(function, arguments[-1], known)
            else:
                self.step(operation, arguments, known)

    def write(self, function, place, known):
        match = re.match(r"\[(\w+)(?:, ([#\w-]+))?\]", place)
        if not match:
            return
        base = known.get(match[1])
        offset = value_of(match[2], known) if match[2] else 0
        if base is not None and offset is not None:
            self.writes[(base + offset) & 0xFFFFFFFF].add(function)
        elif any(v is not None and 0xC0000000 <= v < 0xC0010000 for v in (base, offset)):
            self.unresolved.add(function)

    @staticmethod
    def step(operation, arguments, known):
        if operation in ("bl", "blx"):
            for register in ("r0", "r1", "r2", "r3"):
                known.pop(register, None)
        if not arguments or operation.startswith(("b", "cmp", "cmn", "tst", "push", "pop", "nop")) and operation != "bics":
            return
        target, operands = arguments[0], arguments[1:] if len(arguments) == 3 else arguments
        result = None
        if operation in ("mov", "movs"):
            result = value_of(arguments[-1], known)
        elif operation in ("add", "adds", "sub", "subs", "lsl", "lsls") and len(operands) == 2:
            left, right = (value_of(o, known) for o in operands)
            if left is not None and right is not None:
                result = left + right if operation[0] == "a" else left - right if operation[0] == "s" else left << right
                result &= 0xFFFFFFFF
        known[target] = result


def value_of(operand, known):
    return int(operand[1:], 0) if operand.startswith("#") else known.get(operand)


def hosts(program):
    found = set()
    for _, offset, size in program.sections:
        for text in re.findall(rb"[\x20-\x7e]{6,}", program.data[offset:offset + size]):
            found.update(h.rstrip(":") for h in HOST.findall(text.decode()))
    return found


def main():
    program, failures = Program(ELF), []

    def check(title, unexpected):
        print(f"{'FAIL' if unexpected else 'ok  '} {title}")
        for item in sorted(unexpected):
            print("      ", item)
        failures.extend(unexpected)

    archives = {name: LIBRARIES / f"lib{name}_bk7231n.a" for name in CLOSED}
    check("closed libraries are the public files we studied",
          {n for n, path in archives.items() if hashlib.sha256(path.read_bytes()).hexdigest() != CLOSED[n]})

    closed, bluetooth = set(), set()
    for name, path in archives.items():
        defined = set(re.findall(r"^[0-9a-f]{8} [tT] (\S+)$", run("nm", path), re.M))
        (bluetooth if name == "ble" else closed).update(defined)
    closed &= set(program.names.values())

    check("they never use the network functions",
          {f"{user} -> {name}" for name, users in program.uses.items() if NETWORK.search(name) for user in users & closed})

    writers = set().union(*(program.writes[a] for a in TRANSMIT_REGISTERS))
    check("one function gives frames to the transmitter",
          (writers ^ TRANSMIT_FUNCTION) | {f"unknown address in {f}" for f in program.unresolved})

    for name, expected in FRAME_SENDERS.items():
        check(f"known users of {name}", program.uses[name] ^ expected)

    check("the application cannot send a frame of its own making", RAW_FRAME_ENTRIES & set(program.names.values()))
    check("nothing can start the radio test transmitter",
          (program.pointers["evm_test_via_mac_flag"] ^ TEST_TRANSMITTER) | program.uses["evm_via_mac_begin"])
    check("the Bluetooth stack is absent",
          {n for n in bluetooth & set(program.names.values()) if re.match(r"(gap|gatt|att|l2c|hci|llm|lld|rwip|rwble)", n)})
    check("the SDK journal, which contains the Wi-Fi password, is silent",
          {"__wrap_bk_printf calls something"} if {"bl", "b"} & set(program.bodies["__wrap_bk_printf"]) else set())

    check("no web address", hosts(program) - KNOWN_HOSTS)
    print(f"{len(closed)} closed functions among {len(program.names)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
