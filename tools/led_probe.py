#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = ["python-rtmidi"]
# ///
"""Host side of the LED probe build (firmware/probe/).

Talks SysEx to the probe firmware: sets the 32-bit output words of the SPI1
expander chain, reads the input words back, and runs the MCP23S17 register
read test. Interactive commands:

  mcp            chip test: once with no button held, once holding one
  walk1          a single 1 bit walked through bits 0-31, you name the LED
  walk0          a single 0 bit in all ones, same
  set A [B]      phase 0 output words, hex: first transfer A, second B (= A)
  cycle W0 W1 W2 three phases, each sends Wn in both transfers
  rx             print the input words
  q              quit

Every walk step is appended to the output file as one JSON line.

Usage:
    uv run tools/led_probe.py [--port StarlightDjForHam] [--out led_probe_<ts>.jsonl]
"""

from __future__ import annotations

import argparse
import json
import threading
import time
from pathlib import Path

MFR = 0x7D
CMD_SET_WORDS, CMD_SET_PHASES, CMD_MCP, CMD_REPORT = 1, 2, 3, 4
REPLY_INPUT, REPLY_MCP = 0x10, 0x11
DEFAULT_WORD = 0x0041_0000  # what the operating firmware sends: words {0x0000, 0x0041}


def pack_u32(v: int) -> list[int]:
    return [(v >> (7 * i)) & 0x7F for i in range(5)]


def unpack_u32(b: list[int]) -> int:
    return sum((x & 0x7F) << (7 * i) for i, x in enumerate(b[:5]))


def msg_set_words(phase: int, slot: int, value: int) -> list[int]:
    if not (0 <= phase <= 2 and slot in (0, 1) and 0 <= value <= 0xFFFF_FFFF):
        raise ValueError("phase 0-2, slot 0-1, value 32-bit")
    return [0xF0, MFR, CMD_SET_WORDS, phase, slot, *pack_u32(value), 0xF7]


def msg_phases(n: int) -> list[int]:
    if not 1 <= n <= 3:
        raise ValueError("1-3 phases")
    return [0xF0, MFR, CMD_SET_PHASES, n, 0xF7]


def msg_simple(cmd: int) -> list[int]:
    return [0xF0, MFR, cmd, 0xF7]


def parse_reply(raw: list[int]) -> tuple[str, object] | None:
    """('input', int) or ('mcp', [6 bytes]) for a probe reply, else None."""
    if len(raw) < 4 or raw[0] != 0xF0 or raw[1] != MFR or raw[-1] != 0xF7:
        return None
    body = raw[3:-1]
    if raw[2] == REPLY_INPUT and len(body) == 5:
        return ("input", unpack_u32(body))
    if raw[2] == REPLY_MCP and len(body) == 12:
        return ("mcp", [(body[2 * i] << 4) | body[2 * i + 1] for i in range(6)])
    return None


def mcp_verdict(released: list[int], pressed: list[int]) -> str:
    """Bytes 2 and 5 are the data bytes of the IODIRA and IOCON reads."""
    iodira, iocon = released[2], released[5]
    if released != pressed:
        return ("the reply changes with a button held: the chain returns input data, "
                "so a shift-register chain, not an MCP23S17")
    if iodira == 0xFF and iocon == 0x00:
        return ("IODIRA reads 0xFF and IOCON 0x00, the MCP23S17 reset values, and the "
                "reply does not follow the button: consistent with an MCP23S17")
    return ("the reply is fixed but not the MCP23S17 reset values: no MCP23S17 answer. "
            "Hold a button on the expander (a pad or the left deck buttons) and repeat")


def fmt_word(v: int) -> str:
    return f"0x{v >> 16:04X}_{v & 0xFFFF:04X}"


class Probe:
    def __init__(self, port_match: str) -> None:
        import rtmidi  # imported here so the tests do not need it

        self._lock = threading.Lock()
        self._cv = threading.Condition(self._lock)
        self.input: int | None = None
        self.mcp: list[int] | None = None
        self.inp = rtmidi.MidiIn()
        self.out = rtmidi.MidiOut()
        self.name = self._open(self.inp, port_match)
        self._open(self.out, port_match)
        self.inp.ignore_types(sysex=False, timing=True, active_sense=True)
        self.inp.set_callback(self._on_msg)

    @staticmethod
    def _open(dev, match: str) -> str:
        ports = dev.get_ports()
        idx = next((i for i, p in enumerate(ports) if match.lower() in p.lower()), None)
        if idx is None:
            raise SystemExit(f"no MIDI port matching {match!r} in {ports}")
        dev.open_port(idx)
        return ports[idx]

    def _on_msg(self, event, _data=None) -> None:
        r = parse_reply(list(event[0]))
        if r is None:
            return
        with self._cv:
            if r[0] == "input":
                self.input = r[1]
            else:
                self.mcp = r[1]
            self._cv.notify_all()

    def send(self, msg: list[int]) -> None:
        self.out.send_message(msg)

    def set_phase(self, phase: int, a: int, b: int | None = None) -> None:
        self.send(msg_set_words(phase, 0, a))
        self.send(msg_set_words(phase, 1, a if b is None else b))

    def mcp_test(self, timeout: float = 1.0) -> list[int] | None:
        with self._cv:
            self.mcp = None
        self.send(msg_simple(CMD_MCP))
        with self._cv:
            self._cv.wait_for(lambda: self.mcp is not None, timeout)
            return self.mcp

    def read_input(self, timeout: float = 1.0) -> int | None:
        with self._cv:
            self.input = None
        self.send(msg_simple(CMD_REPORT))
        with self._cv:
            self._cv.wait_for(lambda: self.input is not None, timeout)
            return self.input

    def reset(self) -> None:
        self.send(msg_phases(1))
        self.set_phase(0, DEFAULT_WORD)

    def close(self) -> None:
        self.inp.close_port()
        self.out.close_port()


def walk(probe: Probe, out: Path, zeros: bool) -> None:
    mode = "walk0" if zeros else "walk1"
    print(f"{mode}: for each bit, name the LED(s) that light. Enter = none, "
          "r = show it again, q = stop the walk.")
    probe.send(msg_phases(1))
    bit = 0
    while bit < 32:
        word = (0xFFFF_FFFF ^ (1 << bit)) if zeros else (1 << bit)
        probe.set_phase(0, word)
        time.sleep(0.05)
        answer = input(f"  bit {bit:2d} ({fmt_word(word)})> ").strip()
        if answer.lower() == "q":
            break
        if answer.lower() == "r":
            continue
        entry = {"mode": mode, "bit": bit, "word": word, "leds": answer or None}
        with out.open("a", encoding="utf-8") as f:
            f.write(json.dumps(entry) + "\n")
        bit += 1
    probe.reset()
    print("  outputs back to the default words")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--port", default="StarlightDjForHam")
    ap.add_argument("--out", type=Path,
                    default=Path(f"led_probe_{time.strftime('%Y%m%d_%H%M%S')}.jsonl"))
    args = ap.parse_args()

    probe = Probe(args.port)
    print(f"Probe on {probe.name!r}. Walk results go to {args.out}")
    probe.reset()
    first = probe.read_input()
    if first is None:
        print("No reply to the report request: is the LED probe image flashed?")
    else:
        print(f"Input words: {fmt_word(first)}")
    print(__doc__.split("Interactive commands:")[1].split("Every walk")[0])

    try:
        while True:
            line = input("probe> ").strip().split()
            if not line:
                continue
            cmd, rest = line[0].lower(), line[1:]
            try:
                if cmd == "q":
                    break
                if cmd == "mcp":
                    input("  release every button, then Enter")
                    released = probe.mcp_test()
                    input("  hold a left deck button or a pad, then Enter (keep holding)")
                    pressed = probe.mcp_test()
                    if released is None or pressed is None:
                        print("  no reply")
                        continue
                    print("  released:", " ".join(f"{b:02X}" for b in released))
                    print("  pressed: ", " ".join(f"{b:02X}" for b in pressed))
                    print("  " + mcp_verdict(released, pressed))
                    with args.out.open("a", encoding="utf-8") as f:
                        f.write(json.dumps({"mode": "mcp", "released": released,
                                            "pressed": pressed}) + "\n")
                elif cmd in ("walk1", "walk0"):
                    walk(probe, args.out, zeros=(cmd == "walk0"))
                elif cmd == "set":
                    a = int(rest[0], 16)
                    b = int(rest[1], 16) if len(rest) > 1 else None
                    probe.send(msg_phases(1))
                    probe.set_phase(0, a, b)
                elif cmd == "cycle":
                    words = [int(w, 16) for w in rest[:3]]
                    for p, w in enumerate(words):
                        probe.set_phase(p, w)
                    probe.send(msg_phases(len(words)))
                elif cmd == "rx":
                    v = probe.read_input()
                    print("  " + ("no reply" if v is None else fmt_word(v)))
                else:
                    print("  unknown command")
            except (ValueError, IndexError) as exc:
                print(f"  bad arguments: {exc}")
    except (KeyboardInterrupt, EOFError):
        print()
    finally:
        probe.reset()
        probe.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
