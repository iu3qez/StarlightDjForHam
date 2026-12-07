#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = ["python-rtmidi"]
# ///
"""Interactive control identification on the console.

Asks for one control at a time. You press a button (or move a pot or jog),
then type the name you give it and press Enter. The script shows what MIDI
arrived since the prompt and which profiles.toml entry that matches. Then
Enter accepts and goes to the next control, r discards it and asks again.

Every accepted entry is appended at once to the output file as one JSON
line, so a crash or Ctrl-C loses nothing already accepted.

Usage:
    uv run tools/button_id.py [--port StarlightDjForHam] [--profile profiles.toml]
                              [--out button_id_<timestamp>.jsonl]
"""

from __future__ import annotations

import argparse
import json
import threading
import time
import tomllib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

KIND_TO_TYPE = {"button": "note", "pot": "cc", "jog": "cc"}


def load_layout(profile_path: Path) -> dict[tuple[str, int], dict]:
    """Maps (message type, number) to the profiles.toml control entry."""
    data = tomllib.loads(profile_path.read_text(encoding="utf-8"))
    layout = {}
    for c in data.get("control", []):
        key = (KIND_TO_TYPE[c["kind"]], c["number"])
        layout[key] = {"source": c["source"], "function": c["function"]}
    return layout


def decode(raw: list[int]) -> tuple[str, int, int, int] | None:
    """Returns (type, channel 1-16, number, value) or None for other messages.
    A note-on with velocity 0 counts as a note-off."""
    if len(raw) < 3:
        return None
    status, number, value = raw[0], raw[1], raw[2]
    kind, channel = status & 0xF0, (status & 0x0F) + 1
    if kind == 0x90:
        return ("note", channel, number, value)
    if kind == 0x80:
        return ("note", channel, number, 0)
    if kind == 0xB0:
        return ("cc", channel, number, value)
    return None


def summarize(raws: list[list[int]], layout: dict[tuple[str, int], dict]) -> list[dict]:
    """Groups the messages by (type, channel, number), in order of first arrival."""
    groups: dict[tuple[str, int, int], dict] = {}
    other = 0
    for raw in raws:
        d = decode(raw)
        if d is None:
            other += 1
            continue
        mtype, channel, number, value = d
        g = groups.setdefault(
            (mtype, channel, number),
            {"type": mtype, "channel": channel, "number": number, "count": 0,
             "min": value, "max": value,
             **layout.get((mtype, number), {"source": None, "function": None})},
        )
        g["count"] += 1
        g["min"] = min(g["min"], value)
        g["max"] = max(g["max"], value)
    out = list(groups.values())
    if other:
        out.append({"type": "other", "count": other})
    return out


def describe(groups: list[dict]) -> str:
    if not groups:
        return "  nothing received (this control is not in profiles.toml)"
    lines = []
    for g in groups:
        if g["type"] == "other":
            lines.append(f"  {g['count']} other message(s)")
            continue
        where = (f"{g['source']} ({g['function']})" if g["source"]
                 else "not in profiles.toml")
        lines.append(f"  {g['type']} {g['number']} ch{g['channel']}  x{g['count']}"
                     f"  values {g['min']}..{g['max']}  -> {where}")
    return "\n".join(lines)


class Collector:
    """Thread-safe buffer filled by the rtmidi callback."""

    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._buf: list[list[int]] = []

    def __call__(self, event, _data=None) -> None:
        raw, _delta = event
        with self._lock:
            self._buf.append(list(raw))

    def take(self) -> list[list[int]]:
        with self._lock:
            buf, self._buf = self._buf, []
        return buf


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--port", default="StarlightDjForHam")
    ap.add_argument("--profile", type=Path, default=REPO / "profiles.toml")
    ap.add_argument("--out", type=Path,
                    default=Path(f"button_id_{time.strftime('%Y%m%d_%H%M%S')}.jsonl"))
    args = ap.parse_args()

    import rtmidi  # imported here so the tests do not need it

    layout = load_layout(args.profile)
    midiin = rtmidi.MidiIn()
    ports = midiin.get_ports()
    idx = next((i for i, p in enumerate(ports) if args.port.lower() in p.lower()), None)
    if idx is None:
        print(f"no MIDI port matching {args.port!r} in {ports}")
        return 1
    midiin.open_port(idx)
    midiin.ignore_types(sysex=False, timing=False, active_sense=False)
    collector = Collector()
    midiin.set_callback(collector)

    print(f"Listening on {ports[idx]!r}. Writing to {args.out}")
    print("For each control: press or move it, then type its name and Enter.")
    print("At the name prompt: r = start this control again, q = quit.\n")

    step = 1
    accepted: list[dict] = []
    try:
        while True:
            collector.take()  # drop anything before the prompt
            name = input(f"[{step}] press/move ONE control, then its name> ").strip()
            raws = collector.take()
            if name.lower() == "q":
                break
            if name.lower() == "r" or not name:
                print("  discarded, again\n")
                continue
            groups = summarize(raws, layout)
            print(describe(groups))
            answer = input("  Enter = next, r = redo> ").strip().lower()
            late = collector.take()
            if answer == "r":
                print("  discarded, again\n")
                continue
            if late:
                print(f"  note: {len(late)} message(s) arrived after the name, not stored")
            entry = {"step": step, "name": name, "messages": groups}
            accepted.append(entry)
            with args.out.open("a", encoding="utf-8") as f:
                f.write(json.dumps(entry) + "\n")
            step += 1
            print()
    except (KeyboardInterrupt, EOFError):
        print()
    finally:
        midiin.close_port()

    print(f"\n{len(accepted)} control(s) stored in {args.out}")
    for e in accepted:
        hits = [g for g in e["messages"] if g.get("source")]
        tag = ", ".join(f"{g['source']} ({g['function']})" for g in hits) or "-"
        print(f"  {e['step']:>2}  {e['name']:<24} {tag}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
