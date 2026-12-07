#!/usr/bin/env python3
"""Debug an OXI ONE firmware over USB MIDI, without a debug probe.

The firmware must call debug_init() (bsp/include/debug.h).

  oxi_one_debug.py info                      chip, uptime, last reset, crash state
  oxi_one_debug.py read ADDR [LEN]           read memory or registers (hex dump)
  oxi_one_debug.py read32 ADDR [COUNT]       read 32-bit words
  oxi_one_debug.py write ADDR HEXBYTES       write RAM
  oxi_one_debug.py log [--seconds N]         print the firmware's log until Ctrl-C (or N s)
  oxi_one_debug.py crash [--clear]           show the saved crash report
  oxi_one_debug.py bootloader                restart into the bootloader
  oxi_one_debug.py reset                     restart

ADDR is a number (0x20000000) or, with --elf, a symbol name.
"""

import argparse
import queue
import struct
import subprocess
import sys
import time

HEADER = bytes([0xF0, 0x00, 0x21, 0x5B, 0x00, 0x01, 0x7D])
END = 0xF7
CMD_INFO, CMD_READ, CMD_WRITE, CMD_BOOTLOADER, CMD_RESET, CMD_CRASH_CLEAR, CMD_LOG = 0x01, 0x02, 0x03, 0x04, 0x05, 0x07, 0x10
REPLY = 0x40
READ_MAX = 64
STATUS = {0: "ok", 1: "fault: nothing at that address", 2: "bad arguments"}
TIMEOUT_S = 1.0

CRASH_ADDR = 0x10000000
CRASH_FIELDS = ["magic", "count", "r0", "r1", "r2", "r3", "r12", "lr", "pc", "xpsr", "sp", "exc_return",
                "cfsr", "hfsr", "mmfar", "bfar", "icsr", "millis"]
CRASH_SIZE = (len(CRASH_FIELDS) + 32 + 1) * 4
CRASH_MAGIC = 0x43524153

RESET_FLAGS = [(31, "low power"), (30, "window watchdog"), (29, "independent watchdog"), (28, "software"),
               (27, "power-on"), (26, "reset pin"), (25, "brown-out")]
CFSR_BITS = {0: "IACCVIOL", 1: "DACCVIOL", 3: "MUNSTKERR", 4: "MSTKERR", 5: "MLSPERR", 7: "MMARVALID",
             8: "IBUSERR", 9: "PRECISERR", 10: "IMPRECISERR", 11: "UNSTKERR", 12: "STKERR", 13: "LSPERR",
             15: "BFARVALID", 16: "UNDEFINSTR", 17: "INVSTATE", 18: "INVPC", 19: "NOCP", 24: "UNALIGNED",
             25: "DIVBYZERO"}


def nibbles(data: bytes) -> list:
    out = []
    for b in data:
        out += [b >> 4, b & 0x0F]
    return out


def denibble(data: bytes) -> bytes:
    return bytes((data[i] << 4) | data[i + 1] for i in range(0, len(data) - 1, 2))


class Device:
    def __init__(self, port_name):
        try:
            import rtmidi
        except ImportError:
            sys.exit("python-rtmidi is missing: pip install -r tools/requirements.txt")
        self.out = rtmidi.MidiOut()
        self.inp = rtmidi.MidiIn()
        self.inp.ignore_types(sysex=False, timing=True, active_sense=True)
        self.replies = queue.Queue()
        self.logs = queue.Queue()
        self.inp.set_callback(self._receive)
        name = self._open(self.out, port_name, "output")
        self._open(self.inp, port_name, "input")
        self.name = name

    @staticmethod
    def _open(midi, wanted, kind):
        ports = midi.get_ports()
        if wanted:
            matches = [i for i, n in enumerate(ports) if wanted.lower() in n.lower()]
        else:
            matches = [i for i, n in enumerate(ports) if "oxi one" in n.lower() and "fw update" not in n.lower()]
        if not matches:
            sys.exit(f"no MIDI {kind} matching {wanted or 'OXI ONE'}; ports: {ports}")
        midi.open_port(matches[0])
        return ports[matches[0]]

    def _receive(self, event, _data):
        msg = bytes(event[0])
        if not msg.startswith(HEADER) or len(msg) < len(HEADER) + 2:
            return
        cmd = msg[len(HEADER)]
        body = msg[len(HEADER) + 1:-1]
        if cmd == CMD_LOG:
            self.logs.put(body.decode("ascii", "replace"))
        else:
            self.replies.put((cmd, denibble(body)))

    def send(self, cmd, payload=b""):
        self.out.send_message(list(HEADER) + [cmd] + nibbles(payload) + [END])

    def request(self, cmd, payload=b""):
        while not self.replies.empty():
            self.replies.get_nowait()
        self.send(cmd, payload)
        deadline = time.monotonic() + TIMEOUT_S
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                sys.exit("no answer: is debug_init() in the firmware?")
            try:
                rcmd, data = self.replies.get(timeout=remaining)
            except queue.Empty:
                continue
            if rcmd == cmd | REPLY:
                return data

    def read(self, addr, length):
        out = bytearray()
        while length > 0:
            n = min(length, READ_MAX)
            data = self.request(CMD_READ, struct.pack("<IB", addr, n))
            if data[0] != 0:
                raise IOError(f"read 0x{addr:08X}: {STATUS.get(data[0], data[0])}")
            out += data[5:]
            addr += n
            length -= n
        return bytes(out)

    def write(self, addr, data):
        for i in range(0, len(data), READ_MAX):
            chunk = data[i:i + READ_MAX]
            reply = self.request(CMD_WRITE, struct.pack("<I", addr + i) + chunk)
            if reply[0] != 0:
                raise IOError(f"write 0x{addr + i:08X}: {STATUS.get(reply[0], reply[0])}")


def resolve(value, elf):
    try:
        return int(value, 0)
    except ValueError:
        pass
    if not elf:
        sys.exit(f"{value} is not a number; pass --elf to use symbol names")
    nm = subprocess.run(["arm-none-eabi-nm", "-S", elf], capture_output=True, text=True, check=True).stdout
    for line in nm.splitlines():
        parts = line.split()
        if parts[-1] == value:
            return int(parts[0], 16)
    sys.exit(f"symbol {value} not found in {elf}")


def symbol_size(value, elf):
    if not elf:
        return None
    nm = subprocess.run(["arm-none-eabi-nm", "-S", elf], capture_output=True, text=True, check=True).stdout
    for line in nm.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[-1] == value:
            return int(parts[1], 16)
    return None


def hexdump(addr, data):
    for i in range(0, len(data), 16):
        row = data[i:i + 16]
        text = "".join(chr(b) if 32 <= b < 127 else "." for b in row)
        print(f"{addr + i:08X}  {row.hex(' '):<47}  {text}")


def where(addr, elf):
    if not elf:
        return ""
    out = subprocess.run(["arm-none-eabi-addr2line", "-f", "-C", "-e", elf, hex(addr & ~1)],
                         capture_output=True, text=True).stdout.split("\n")
    return f"  {out[0]} ({out[1]})" if len(out) > 1 and out[0] != "??" else ""


def cmd_info(dev, args):
    d = dev.request(CMD_INFO)
    version, idcode, flash_kb = d[0], struct.unpack_from("<I", d, 1)[0], struct.unpack_from("<H", d, 5)[0]
    uid = d[7:19]
    millis, csr = struct.unpack_from("<II", d, 19)
    crash, crashes = d[27], d[28]
    name = d[29:].decode("ascii", "replace")
    causes = [label for bit, label in RESET_FLAGS if csr >> bit & 1] or ["unknown"]
    print(f"port        {dev.name}")
    print(f"firmware    {name}")
    print(f"uptime      {millis / 1000:.1f} s")
    print(f"last reset  {', '.join(causes)} (RCC_CSR 0x{csr:08X})")
    print(f"chip        IDCODE 0x{idcode:08X} (device 0x{idcode & 0xFFF:03X}, rev 0x{idcode >> 16:04X}), "
          f"{flash_kb} KB flash, UID {uid.hex()}")
    print(f"crash       {'saved report' if crash else 'none'}{f', {crashes} in a row' if crash and crashes else ''}"
          f" (debug protocol {version})")


def cmd_read(dev, args):
    addr = resolve(args.addr, args.elf)
    length = int(args.len, 0) if args.len else (symbol_size(args.addr, args.elf) or 16)
    hexdump(addr, dev.read(addr, length))


def cmd_read32(dev, args):
    addr = resolve(args.addr, args.elf)
    count = int(args.count, 0) if args.count else 1
    data = dev.read(addr, 4 * count)
    for i in range(count):
        print(f"{addr + 4 * i:08X}  0x{struct.unpack_from('<I', data, 4 * i)[0]:08X}")


def cmd_write(dev, args):
    addr = resolve(args.addr, args.elf)
    dev.write(addr, bytes.fromhex(args.data))
    print("ok")


def cmd_log(dev, args):
    print(f"log from {dev.name} (Ctrl-C to stop)")
    stop = time.monotonic() + args.seconds if args.seconds else None
    try:
        while stop is None or time.monotonic() < stop:
            try:
                print(dev.logs.get(timeout=0.2), flush=True)
            except queue.Empty:
                pass
    except KeyboardInterrupt:
        pass


def cmd_crash(dev, args):
    data = dev.read(CRASH_ADDR, CRASH_SIZE)
    words = struct.unpack(f"<{CRASH_SIZE // 4}I", data)
    rec = dict(zip(CRASH_FIELDS, words))
    if rec["magic"] != CRASH_MAGIC:
        print("no crash report saved")
        return
    flags = [name for bit, name in CFSR_BITS.items() if rec["cfsr"] >> bit & 1]
    vector = rec["xpsr"] & 0x1FF   # the exception that was running when it crashed
    names = {0: "the main program (thread mode)", 2: "NMI", 3: "HardFault", 11: "SVCall", 14: "PendSV", 15: "SysTick"}
    context = names.get(vector, f"interrupt {vector - 16} (exception {vector})" if vector >= 16 else f"exception {vector}")
    streak = f", {rec['count']} in a row" if rec["count"] > 1 else ""
    print(f"crash after {rec['millis'] / 1000:.3f} s in {context}{streak}")
    print(f"pc   0x{rec['pc']:08X}{where(rec['pc'], args.elf)}")
    print(f"lr   0x{rec['lr']:08X}{where(rec['lr'], args.elf)}")
    print(f"sp   0x{rec['sp']:08X}   xpsr 0x{rec['xpsr']:08X}")
    for r in ("r0", "r1", "r2", "r3", "r12"):
        print(f"{r:<4} 0x{rec[r]:08X}")
    print(f"cfsr 0x{rec['cfsr']:08X} {' '.join(flags)}   hfsr 0x{rec['hfsr']:08X}")
    if rec["cfsr"] & (1 << 15):
        print(f"bus fault address  0x{rec['bfar']:08X}")
    if rec["cfsr"] & (1 << 7):
        print(f"memory fault address  0x{rec['mmfar']:08X}")
    stack = words[len(CRASH_FIELDS):len(CRASH_FIELDS) + 32]
    words_in_ram = max(0, min(32, (0x20020000 - rec["sp"]) // 4)) if rec["sp"] >= 0x20000000 else 32
    stack = stack[:words_in_ram]
    print("stack:")
    for i in range(0, len(stack), 4):
        print(f"  {rec['sp'] + 4 * i:08X}  " + " ".join(f"{w:08X}" for w in stack[i:i + 4]))
    if args.elf:
        code = [w for w in stack[8:] if 0x08004000 <= (w & ~1) < 0x08080000 and w & 1]
        if code:
            print("possible return addresses on the stack:")
            for w in code:
                print(f"  0x{w:08X}{where(w, args.elf)}")
    if args.clear:
        dev.request(CMD_CRASH_CLEAR)
        print("cleared")


def cmd_bootloader(dev, args):
    dev.send(CMD_BOOTLOADER)
    print("restarting into the bootloader")


def cmd_reset(dev, args):
    dev.send(CMD_RESET)
    print("restarting")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", help="MIDI port name to match (default: the first OXI ONE port)")
    parser.add_argument("--elf", help="the firmware's .elf, for symbol names and source lines")
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("info").set_defaults(func=cmd_info)
    p = sub.add_parser("read")
    p.add_argument("addr")
    p.add_argument("len", nargs="?")
    p.set_defaults(func=cmd_read)
    p = sub.add_parser("read32")
    p.add_argument("addr")
    p.add_argument("count", nargs="?")
    p.set_defaults(func=cmd_read32)
    p = sub.add_parser("write")
    p.add_argument("addr")
    p.add_argument("data", help="bytes as hex, e.g. 01ff")
    p.set_defaults(func=cmd_write)
    p = sub.add_parser("log")
    p.add_argument("--seconds", type=float)
    p.set_defaults(func=cmd_log)
    p = sub.add_parser("crash")
    p.add_argument("--clear", action="store_true")
    p.set_defaults(func=cmd_crash)
    sub.add_parser("bootloader").set_defaults(func=cmd_bootloader)
    sub.add_parser("reset").set_defaults(func=cmd_reset)

    args = parser.parse_args()
    dev = Device(args.port)
    try:
        args.func(dev, args)
    except IOError as error:
        sys.exit(f"error: {error}")


if __name__ == "__main__":
    main()
