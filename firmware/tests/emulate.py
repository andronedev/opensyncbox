"""Runs the Rust core out of the final Wi-Fi module firmware in an ARM emulator and compares it with the host build.

Usage: emulate.py firmware.elf libopensyncbox.dylib
"""

import ctypes
import random
import sys

from elftools.elf.elffile import ELFFile
from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_ARM, Uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_SP, UC_CPU_ARM_946

WIDTH, HEIGHT, FRAME = 48, 27, 4416
STACK_TOP, STACK_SIZE = 0x20100000, 0x10000
WORK = 0x20200000
RETURN = 0x20300000


class Board:
    def __init__(self, path):
        self.uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        self.uc.ctl_set_cpu_model(UC_CPU_ARM_946)
        with open(path, "rb") as file:
            elf = ELFFile(file)
            symbols = elf.get_section_by_name(".symtab").iter_symbols()
            self.symbols = {s.name: s["st_value"] for s in symbols if s.name.startswith("osb_")}
            segments = [s for s in elf.iter_segments("PT_LOAD") if s["p_memsz"]]
            pages = set()
            for s in segments:
                for start, size in ((s["p_vaddr"], s["p_memsz"]), (s["p_paddr"], s["p_filesz"])):
                    pages.update(range(start >> 12, (start + size + 0xFFF) >> 12))
            for page in pages:
                self.uc.mem_map(page << 12, 0x1000)
            for s in segments:
                self.uc.mem_write(s["p_vaddr"], s.data())
        self.uc.mem_map(STACK_TOP - STACK_SIZE, STACK_SIZE)
        self.uc.mem_map(WORK, 0x10000)
        self.uc.mem_map(RETURN, 0x1000)
        self.instructions = 0
        self.deepest = 0

    def call(self, name, *args, count=False):
        self.uc.mem_write(STACK_TOP - STACK_SIZE, b"\xCC" * STACK_SIZE)
        stack = STACK_TOP - 64
        for i, value in enumerate(args[:4]):
            self.uc.reg_write(UC_ARM_REG_R0 + i, value & 0xFFFFFFFF)
        self.uc.reg_write(UC_ARM_REG_SP, stack)
        self.uc.reg_write(UC_ARM_REG_LR, RETURN)
        self.instructions = 0
        hook = None
        if count:
            hook = self.uc.hook_add(UC_HOOK_CODE, self._count)
        self.uc.emu_start(self.symbols[name], RETURN, count=200_000_000)
        if hook:
            self.uc.hook_del(hook)
        used = self.uc.mem_read(STACK_TOP - STACK_SIZE, STACK_SIZE - 64)
        self.deepest = max(self.deepest, len(used) - (len(used) - len(used.lstrip(b"\xCC"))))
        return ctypes.c_int32(self.uc.reg_read(UC_ARM_REG_R0)).value

    def _count(self, *_):
        self.instructions += 1


def picture(paint):
    cells = bytes(v for y in range(HEIGHT) for x in range(WIDTH) for v in paint(x, y))
    total = sum(cells) & 0xFFFF
    head = b"SBG2" + bytes([WIDTH, HEIGHT, 255 - WIDTH, 255 - HEIGHT, 0, total & 255, total >> 8, 1])
    return head + b"\x5A\xA5\xC3\x3C" + cells + bytes(512)


def main(elf, library):
    board = Board(elf)
    host = ctypes.CDLL(library)
    host.osb_start.restype = ctypes.c_void_p
    host.osb_encode.restype = ctypes.c_size_t
    engine, host_engine = board.call("osb_start") & 0xFFFFFFFF, ctypes.c_void_p(host.osb_start())

    rng = random.Random(1)
    frames = [picture(lambda x, y: (rng.randrange(256), rng.randrange(256), rng.randrange(256))) for _ in range(4)]
    frames.append(picture(lambda x, y: (x * 5, y * 9, 255 - x * 5)))
    frames.append(picture(lambda x, y: (200, 120, 40) if 4 <= y < 23 else (0, 0, 0)))
    damaged = bytearray(frames[0])
    damaged[900] ^= 4
    frames.append(bytes(damaged))

    # Colours from the network for zones 2 and 3, and one that claims more than it holds.
    live = bytes([0x41, 1, 1, 1, 0, 0, 0, 6, 0, 6, 200, 100, 50, 1, 2, 3])
    # Left out of a firmware built without live_colours.
    live_step = 10 if "osb_ddp" in board.symbols else None

    now, compared, slowest = 0xFFFFF000, 0, {}
    # Every transfer, then modes and an odd layout, then a plain colour.
    for settings in ({}, {10: 2}, {10: 3, 9: 1}, {10: 1, 9: 2, 0: 5, 1: 9, 2: 7, 3: 4, 5: 1, 6: 2, 7: 40, 8: 2},
                     {22: 1, 23: 0xC08040, 11: 37}):
        for setting, value in settings.items():
            board.call("osb_set", engine, setting, value)
            host.osb_set(host_engine, setting, value)
        for step in range(24):
            frame = frames[(step // 4) % len(frames)] if step < 20 else frames[-1]
            now = (now + 8333) & 0xFFFFFFFF
            count = step in (0, 1, 23)
            if step % 2 == 0:
                board.uc.mem_write(WORK, frame)
                result = board.call("osb_push", engine, WORK, FRAME, now, count=count)
                assert result == host.osb_push(host_engine, frame, FRAME, ctypes.c_uint32(now)), "push"
                slowest["push"] = max(slowest.get("push", 0), board.instructions)
            if step == live_step:
                for packet, expected in ((live, 1), (live[:-1], 0)):
                    board.uc.mem_write(WORK, packet)
                    assert board.call("osb_ddp", engine, WORK, len(packet), now) == expected, "live colours"
                    assert host.osb_ddp(host_engine, packet, len(packet), ctypes.c_uint32(now)) == expected
            board.call("osb_tick", engine, now, count=count)
            slowest["tick"] = max(slowest.get("tick", 0), board.instructions)
            host.osb_tick(host_engine, ctypes.c_uint32(now))
            size = board.call("osb_encode", engine, WORK + 0x8000, 1536, count=count)
            slowest["encode"] = max(slowest.get("encode", 0), board.instructions)
            out = ctypes.create_string_buffer(1536)
            assert size == host.osb_encode(host_engine, out, 1536), "size"
            assert bytes(board.uc.mem_read(WORK + 0x8000, size)) == out.raw[:size], f"strip bytes differ at step {step}"
            compared += 1
        report = ctypes.create_string_buffer(12)
        told = board.call("osb_ambient", engine, WORK, now, count=True)
        slowest["ambient"] = max(slowest.get("ambient", 0), board.instructions)
        assert told == host.osb_ambient(host_engine, report, ctypes.c_uint32(now)), "ambient"
        assert not told or bytes(board.uc.mem_read(WORK, 12)) == report.raw, "ambient colours differ"
        now = (now + 2_500_000) & 0xFFFFFFFF  # the live colours are over

    print(f"{compared} strip updates identical on the chip and on the host")
    print(f"Live colours: {'identical' if live_step else 'not in this firmware'}")
    print(f"Deepest stack: {board.deepest} bytes")
    for name, count in slowest.items():
        print(f"Slowest {name}: {count} instructions")


main(*sys.argv[1:])
