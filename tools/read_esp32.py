"""Read-only ESP32 flash backup for a Raspberry Pi, checked against the chip's own MD5.

Usage: python read_esp32.py 230400   (writes esp32-1.bin, needs esptool 5 and sudo for pinctrl)
"""
import hashlib, os, subprocess, sys, time
from esptool.targets.esp32 import ESP32ROM
PORT, SIZE, BLK = "/dev/ttyAMA0", 0x400000, 0x10000
os.umask(0o077)
gpio = lambda *a: subprocess.run(["sudo", "pinctrl", "set", "14", *a], check=True)

def attach(found):
    esp = ESP32ROM(PORT, found)
    esp.connect("no-reset", attempts=2)
    return esp

def main():
    gpio("a0", "pn")
    esp = None
    for baud in (460800, 115200, 230400):
        try:
            esp = attach(baud); print("link found at", baud, "stub", esp.sync_stub_detected, flush=True); break
        except Exception as e:
            print("no link at", baud, str(e)[:70], flush=True)
            try: esp and esp._port.close()
            except Exception: pass
    else:
        return 3
    stub = esp.STUB_CLASS(esp) if esp.sync_stub_detected else esp.run_stub()
    target = int(sys.argv[1])
    if baud != target:
        stub.change_baud(target)
    stub.flash_set_parameters(SIZE)
    out, t0, retries = bytearray(), time.time(), 0
    while len(out) < SIZE:
        for attempt in range(5):
            try:
                b = stub.read_flash(len(out), BLK)
                assert len(b) == BLK
                out += b; break
            except Exception as e:
                retries += 1; print(hex(len(out)), "retry", str(e)[:70], flush=True)
                time.sleep(0.5); stub.flush_input()
        else:
            return 4
        if len(out) == BLK * 4: print("rate %.0f kB/s" % (len(out) / 1024 / (time.time() - t0)), flush=True)
    local, chip = hashlib.md5(out).hexdigest(), stub.flash_md5sum(0, SIZE)
    open("esp32-1.bin", "wb").write(out)
    print("retries", retries, "seconds", round(time.time() - t0)); print("MD5 MATCH" if local == chip else "MD5 MISMATCH")
    print("sha256", hashlib.sha256(out).hexdigest())
    return 0 if local == chip else 5
try: rc = main()
finally: gpio("ip", "pn")
sys.exit(rc)
