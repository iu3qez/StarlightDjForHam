#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = []
# ///
"""deskHPSDR injection script (U9, KD4, KTD12).

Puts the StarlightDjForHam layout into a deskHPSDR props file, or takes it
back out. deskHPSDR has no mapping import (R15), so this script edits the
props file directly, in the same key shape deskHPSDR's own midiSaveState /
midiRestoreState read and write (deskhpsdr src/midi_menu.c:1090-1254,
commit 5d36ec1).

Usage:
    uv run tools/deskhpsdr_inject.py --props <path> [--replace] [--dry-run]
    uv run tools/deskhpsdr_inject.py --props <path> --restore

Steps, in order (KTD12):
  1. Refuse while a process named "deskhpsdr" is running.
  2. Refuse unless the file has property_version=3.00.
  3. Abort, listing each differing number and its existing entries, unless
     the existing entry is identical to the one this layout would generate
     (already injected), is deskHPSDR's own entries=0 filler for an unbound
     number (midiSaveState writes this for all 129 numbers it does not use;
     src/midi_menu.c:1130-1174), or --replace is given.
  4. If the resulting file would be byte-identical to the current one,
     write nothing (no backup either) and report "already injected,
     nothing written". Otherwise write a timestamped backup next to the
     file.
  5. Remove every existing midi[N] block for this layout's numbers, and
     write them again (updates midi[N].entries accordingly).
  6. Add the device name to the first free mididevice[] slot, if absent.
  7. Write through a temporary file and os.replace.

Running inject twice in a row is safe: the second run changes nothing and
writes no extra backup.

--restore saves the file's current content to a timestamped .prerestore
copy (never itself a restore point), then puts back the newest backup that
does not already contain this layout's generated blocks, byte for byte.

Rows are read through tools/profiles/generate.py's validation and JSON
intermediate (imported directly, not re-implemented here), so a layout rule
change only has to be made in one place.
"""

from __future__ import annotations

import argparse
import datetime
import importlib.util
import json
import os
import re
import subprocess
import sys
import tempfile
import types
from pathlib import Path
from typing import Callable, Sequence

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent
DEFAULT_PROFILE_PATH = REPO_ROOT / "profiles.toml"
DEFAULT_FUNCTIONS_PATH = REPO_ROOT / "docs" / "functions.md"
GENERATE_PATH = SCRIPT_DIR / "profiles" / "generate.py"

# deskhpsdr src/property.h:25 PROPERTY_VERSION 3.0, written as "%0.2f".
PROPERTY_VERSION_REQUIRED = "3.00"

# deskhpsdr src/alsa_midi.h:27.
MAX_MIDI_DEVICES = 10

# deskhpsdr src/midi_menu.c:1098-1100: the filler value for an empty
# mididevice[] slot.
NO_MIDI_DEVICE_FOUND = "NO_MIDI_DEVICE_FOUND"

# deskhpsdr src/midi_menu.c:1259-1308 (Type2String / Event2String).
KIND_TYPE = {"jog": "WHEEL", "pot": "KNOB/SLIDER", "button": "KEY"}
KIND_EVENT = {"jog": "CTRL", "pot": "CTRL", "button": "NOTE"}

MIDI_KEY_RE = re.compile(r"^midi\[(\d+)\]\.(.+)$")
MIDIDEVICE_KEY_RE = re.compile(r"^mididevice\[(\d+)\]\.name$")
BACKUP_SUFFIX_RE_TEMPLATE = r"\.\d{20}\.bak$"


# ---------------------------------------------------------------------------
# generate.py (U2) reuse
# ---------------------------------------------------------------------------


def _load_generate_module(path: Path = GENERATE_PATH) -> types.ModuleType:
    """Import tools/profiles/generate.py directly. It is a standalone PEP 723
    script, not a package, so it is loaded by file path."""
    spec = importlib.util.spec_from_file_location("starlight_profiles_generate", path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot load generator module from {path}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_layout_rows(profile_path: Path, functions_path: Path) -> tuple[dict, list[dict]]:
    """Validate profiles.toml with generate.py and return (global, control
    rows) read back through its JSON intermediate (KD10: validation lives in
    one place)."""
    generate = _load_generate_module()
    data = generate.load_profile(profile_path)
    functions = generate.load_functions(functions_path)
    generate.validate_layout(data, functions)  # raises generate.ValidationError
    payload = json.loads(generate.render_json(data))
    return payload["global"], payload["control"]


# ---------------------------------------------------------------------------
# Process check (injectable for tests)
# ---------------------------------------------------------------------------


def deskhpsdr_is_running() -> bool:
    """True when a process named exactly "deskhpsdr" is running.

    Uses `pgrep -x deskhpsdr` (KTD12 step 1). Never touches a real props
    file when it returns True. Tests pass their own process_check callable
    instead of calling this, so they do not depend on what is actually
    running on the machine.
    """
    try:
        result = subprocess.run(
            ["pgrep", "-x", "deskhpsdr"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
    except FileNotFoundError:
        # No pgrep on this machine: cannot confirm deskhpsdr is absent, but
        # there is nothing safer to fall back to here than "not running".
        return False
    return result.returncode == 0


# ---------------------------------------------------------------------------
# Props file: line-level parsing and editing
# ---------------------------------------------------------------------------


def split_kv(line: str) -> tuple[str, str] | None:
    """First-'=' split, matching deskhpsdr src/property.c loadProperties.
    Comment lines (leading '#') and lines with no '=' are not key/value."""
    if line.startswith("#") or "=" not in line:
        return None
    name, value = line.split("=", 1)
    return name, value


def find_property_version(lines: list[str]) -> str | None:
    for line in lines:
        kv = split_kv(line)
        if kv is not None and kv[0] == "property_version":
            return kv[1]
    return None


def all_midi_blocks(lines: list[str]) -> dict[int, dict[str, str]]:
    """Every existing "midi[<number>].<suffix>" key/value in the file, keyed
    by number and then by suffix (e.g. "entries", "entry[0].channel",
    "entry[0].channel[0].event"). One pass over lines, grouping by the
    captured number, instead of rescanning all lines per number."""
    blocks: dict[int, dict[str, str]] = {}
    for line in lines:
        kv = split_kv(line)
        if kv is None:
            continue
        name, value = kv
        m = MIDI_KEY_RE.match(name)
        if m is not None:
            blocks.setdefault(int(m.group(1)), {})[m.group(2)] = value
    return blocks


def existing_midi_block(lines: list[str], number: int) -> dict[str, str]:
    """Every existing "midi[<number>].<suffix>" key/value in the file, keyed
    by suffix (e.g. "entries", "entry[0].channel",
    "entry[0].channel[0].event")."""
    return all_midi_blocks(lines).get(number, {})


def strip_number_lines(lines: list[str], numbers: set[int]) -> list[str]:
    """Remove every "midi[N].*" line for N in numbers (KTD12 step 5)."""
    kept: list[str] = []
    for line in lines:
        kv = split_kv(line)
        if kv is not None:
            m = MIDI_KEY_RE.match(kv[0])
            if m is not None and int(m.group(1)) in numbers:
                continue
        kept.append(line)
    return kept


def generated_block(row: dict, channel0: int) -> dict[str, str]:
    """The midi[N].* key/value pairs deskHPSDR's midiSaveState would write
    for this row, keyed by suffix (KTD12 step 3, R15).

    Jog rows get the wheel bands: rgt 127..127 is one step right, lft 1..1
    is one step left, every other band disabled (-1), per R15 and
    src/midi_menu.c:1200-1211 for the disabled-band constant.
    """
    kind = row["kind"]
    prefix = f"entry[0].channel[{channel0}]"
    block: dict[str, str] = {
        "entries": "1",
        "entry[0].channel": str(channel0),
        f"{prefix}.event": KIND_EVENT[kind],
        f"{prefix}.type": KIND_TYPE[kind],
        f"{prefix}.action": row["desk_action"],
    }
    if kind == "jog":
        bands = (
            ("vfl1", -1), ("vfl2", -1),
            ("fl1", -1), ("fl2", -1),
            ("lft1", 1), ("lft2", 1),
            ("rgt1", 127), ("rgt2", 127),
            ("fr1", -1), ("fr2", -1),
            ("vfr1", -1), ("vfr2", -1),
        )
        for name, value in bands:
            block[f"{prefix}.{name}"] = str(value)
    return block


def render_block_lines(number: int, block: dict[str, str]) -> list[str]:
    return [f"midi[{number}].{suffix}={value}" for suffix, value in block.items()]


def build_target_blocks(control_rows: list[dict], channel: int) -> dict[int, dict[str, str]]:
    """One generated block per row that has a desk_action. Rows with no
    desk_action (the break-in gap, R19) are not injected: deskHPSDR has
    nothing to bind them to."""
    channel0 = channel - 1  # layout channel 1 -> stored channel index 0
    blocks: dict[int, dict[str, str]] = {}
    for row in control_rows:
        if not row.get("desk_action"):
            continue
        blocks[int(row["number"])] = generated_block(row, channel0)
    return blocks


def is_filler_block(block: dict[str, str]) -> bool:
    """True for a block that is only deskHPSDR's own "no binding here"
    filler: midiSaveState (src/midi_menu.c:1130-1174) writes
    midi[i].entries=0 for every one of the 129 numbers that has no bound
    command, with no entry[...] keys at all. Such a block carries no real
    binding and must be treated the same as a missing one."""
    return block.get("entries") == "0" and not any(k.startswith("entry[") for k in block)


def find_conflicts(
    lines: list[str], blocks: dict[int, dict[str, str]]
) -> list[tuple[int, dict[str, str], dict[str, str]]]:
    """Numbers whose existing entry differs from what this layout would
    write. An existing entry identical to the generated one is already
    injected, not a conflict. A missing entry, and deskHPSDR's own
    entries=0 filler for an unbound number, are not conflicts either."""
    all_existing = all_midi_blocks(lines)
    conflicts = []
    for number, generated in blocks.items():
        existing = all_existing.get(number, {})
        if existing and not is_filler_block(existing) and existing != generated:
            conflicts.append((number, existing, generated))
    return conflicts


def format_conflicts(conflicts: list[tuple[int, dict[str, str], dict[str, str]]]) -> str:
    out: list[str] = ["conflicting existing entries (use --replace to overwrite):"]
    for number, existing, generated in conflicts:
        out.append(f"  midi[{number}]:")
        for suffix in sorted(set(existing) | set(generated)):
            old = existing.get(suffix, "<absent>")
            new = generated.get(suffix, "<absent>")
            if old != new:
                out.append(f"    .{suffix}: existing={old!r} generated={new!r}")
    return "\n".join(out)


def apply_device_slot(lines: list[str], device_name: str) -> tuple[list[str], str | None]:
    """Add device_name to the first free mididevice[] slot (KTD12 step 6).

    A slot is free when its key is absent or its value is
    NO_MIDI_DEVICE_FOUND (src/midi_menu.c:1098-1100, the filler deskHPSDR
    writes for every unused slot up to MAX_MIDI_DEVICES). Does nothing if
    device_name is already present in any slot. Returns (new_lines, the
    added/changed line, or None if nothing changed).
    """
    present: dict[int, str] = {}
    for line in lines:
        kv = split_kv(line)
        if kv is None:
            continue
        m = MIDIDEVICE_KEY_RE.match(kv[0])
        if m is not None:
            present[int(m.group(1))] = kv[1]

    if device_name in present.values():
        return list(lines), None

    target_idx = None
    for idx in range(MAX_MIDI_DEVICES):
        if present.get(idx, NO_MIDI_DEVICE_FOUND) == NO_MIDI_DEVICE_FOUND:
            target_idx = idx
            break
    if target_idx is None:
        return list(lines), None  # all MAX_MIDI_DEVICES slots occupied

    new_line = f"mididevice[{target_idx}].name={device_name}"
    result: list[str] = []
    replaced = False
    for line in lines:
        kv = split_kv(line)
        m = MIDIDEVICE_KEY_RE.match(kv[0]) if kv is not None else None
        if not replaced and m is not None and int(m.group(1)) == target_idx:
            result.append(new_line)
            replaced = True
            continue
        result.append(line)
    if not replaced:
        result.append(new_line)
    return result, new_line


# ---------------------------------------------------------------------------
# Atomic write, backup, restore
# ---------------------------------------------------------------------------


def _atomic_write(path: Path, data: bytes, *, _fail_before_rename: bool = False) -> None:
    """Write via a temp file in the same directory, then os.replace (KTD12
    step 7). _fail_before_rename simulates a crash between the temp write
    and the rename, for the "interrupted write leaves the original intact"
    test: the temp file is removed and the original path is never touched.
    """
    fd, tmp_name = tempfile.mkstemp(prefix=path.name + ".", suffix=".tmp", dir=str(path.parent))
    try:
        with os.fdopen(fd, "wb") as fh:
            fh.write(data)
            fh.flush()
            os.fsync(fh.fileno())
        if _fail_before_rename:
            raise RuntimeError("simulated failure before rename")
        os.replace(tmp_name, path)
    except BaseException:
        try:
            os.unlink(tmp_name)
        except OSError:
            pass
        raise


def write_backup(props_path: Path, original_text: str) -> Path:
    """Timestamped backup next to the file (KTD12 step 4), byte-identical to
    what was read (the microsecond-resolution, zero-padded timestamp both
    avoids same-second collisions and sorts chronologically as a string)."""
    timestamp = datetime.datetime.now().strftime("%Y%m%d%H%M%S%f")
    backup_path = props_path.with_name(f"{props_path.name}.{timestamp}.bak")
    backup_path.write_bytes(original_text.encode("utf-8"))
    return backup_path


def write_prerestore_backup(props_path: Path, current_text: str) -> Path:
    """Timestamped copy of the file's content right before --restore
    overwrites it. Suffixed ".prerestore", not ".bak", so
    find_latest_backup never picks it as a restore point."""
    timestamp = datetime.datetime.now().strftime("%Y%m%d%H%M%S%f")
    path = props_path.with_name(f"{props_path.name}.{timestamp}.prerestore")
    path.write_bytes(current_text.encode("utf-8"))
    return path


def _backup_already_has_layout(path: Path, blocks: dict[int, dict[str, str]]) -> bool:
    """True when this backup's content already contains every one of this
    layout's generated midi[N] blocks, i.e. it was taken after an
    injection rather than before one."""
    if not blocks:
        return False
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except OSError:
        return False
    existing = all_midi_blocks(lines)
    return all(existing.get(number) == generated for number, generated in blocks.items())


def find_latest_backup(
    props_path: Path, blocks: dict[int, dict[str, str]] | None = None
) -> Path | None:
    """The backup to restore from. Newest by name (the timestamp sorts
    chronologically as a string), except that a backup which already
    contains this layout's generated blocks is skipped in favour of an
    older one that does not (finding #5: a re-run of inject that found
    nothing to change writes no new backup, but an older leftover
    already-injected backup, or one from a run that did change something
    else, must not become the restore point). With a single backup, or
    with no blocks to check against, the newest one is returned as
    before."""
    pattern = re.compile(re.escape(props_path.name) + BACKUP_SUFFIX_RE_TEMPLATE)
    if not props_path.parent.is_dir():
        return None
    candidates = [p for p in props_path.parent.iterdir() if pattern.match(p.name)]
    if not candidates:
        return None
    candidates.sort(key=lambda p: p.name, reverse=True)
    if blocks:
        for candidate in candidates:
            if not _backup_already_has_layout(candidate, blocks):
                return candidate
    return candidates[0]


# ---------------------------------------------------------------------------
# Commands
# ---------------------------------------------------------------------------


def run_inject(
    props_path: Path,
    *,
    replace: bool,
    dry_run: bool,
    process_check: Callable[[], bool],
    profile_path: Path = DEFAULT_PROFILE_PATH,
    functions_path: Path = DEFAULT_FUNCTIONS_PATH,
    _fail_before_rename: bool = False,
    out=sys.stdout,
    err=sys.stderr,
) -> int:
    # Step 1: refuse while deskhpsdr is running.
    if process_check():
        print(f"deskhpsdr is running; refusing to touch {props_path}", file=err)
        return 1

    if not props_path.is_file():
        print(f"{props_path}: no such file", file=err)
        return 1

    original_text = props_path.read_text(encoding="utf-8")
    lines = original_text.splitlines()

    # Step 2: refuse unless property_version=3.00.
    version = find_property_version(lines)
    if version != PROPERTY_VERSION_REQUIRED:
        print(
            f"{props_path}: property_version={version!r}, expected "
            f"{PROPERTY_VERSION_REQUIRED!r}; refusing",
            file=err,
        )
        return 1

    try:
        global_section, control_rows = load_layout_rows(profile_path, functions_path)
    except Exception as exc:  # generate.ValidationError, OSError, TOMLDecodeError
        print(f"{profile_path}: invalid layout: {exc}", file=err)
        return 1

    device_name = global_section["device_name"]
    channel = int(global_section["channel"])
    blocks = build_target_blocks(control_rows, channel)

    # Step 3: content-match conflict check.
    conflicts = find_conflicts(lines, blocks)
    if conflicts and not replace:
        print(format_conflicts(conflicts), file=err)
        return 1
    if conflicts and replace:
        print(format_conflicts(conflicts), file=err)

    new_lines = strip_number_lines(lines, set(blocks))
    for number, block in blocks.items():
        new_lines.extend(render_block_lines(number, block))
    new_lines, device_line = apply_device_slot(new_lines, device_name)

    if dry_run:
        for number, block in blocks.items():
            for line in render_block_lines(number, block):
                print(line, file=out)
        if device_line is not None:
            print(device_line, file=out)
        return 0

    new_content = ("\n".join(new_lines) + "\n").encode("utf-8") if new_lines else b""

    # Nothing would change: do not touch the file or write a backup for it
    # (finding #5). This is the common case of re-running inject after an
    # earlier, identical run.
    if new_content == original_text.encode("utf-8"):
        print("already injected, nothing written", file=out)
        return 0

    # Step 4: timestamped backup.
    backup_path = write_backup(props_path, original_text)

    # Steps 5-7: rewrite and atomic replace.
    try:
        _atomic_write(props_path, new_content, _fail_before_rename=_fail_before_rename)
    except Exception as exc:
        print(f"{props_path}: failed to write ({exc}); backup is at {backup_path}", file=err)
        return 1

    print(f"injected layout into {props_path} (backup: {backup_path})", file=out)
    return 0


def run_restore(
    props_path: Path,
    *,
    process_check: Callable[[], bool],
    profile_path: Path = DEFAULT_PROFILE_PATH,
    functions_path: Path = DEFAULT_FUNCTIONS_PATH,
    _fail_before_rename: bool = False,
    out=sys.stdout,
    err=sys.stderr,
) -> int:
    if process_check():
        print(f"deskhpsdr is running; refusing to touch {props_path}", file=err)
        return 1

    # Load this layout's generated blocks so find_latest_backup can skip a
    # backup that already contains them. Restore must still work even when
    # profiles.toml cannot be loaded (e.g. it changed since the backup was
    # taken); fall back to plain newest-first in that case.
    blocks: dict[int, dict[str, str]] = {}
    try:
        global_section, control_rows = load_layout_rows(profile_path, functions_path)
        blocks = build_target_blocks(control_rows, int(global_section["channel"]))
    except Exception:
        blocks = {}

    backup_path = find_latest_backup(props_path, blocks)
    if backup_path is None:
        print(f"no backup found for {props_path}", file=err)
        return 1

    # Save the current content before overwriting it (residual finding):
    # a backup that never gets picked as a restore point of its own.
    prerestore_path = None
    if props_path.is_file():
        current_text = props_path.read_text(encoding="utf-8")
        prerestore_path = write_prerestore_backup(props_path, current_text)

    raw = backup_path.read_bytes()
    try:
        _atomic_write(props_path, raw, _fail_before_rename=_fail_before_rename)
    except Exception as exc:
        print(f"{props_path}: failed to restore ({exc})", file=err)
        return 1

    if prerestore_path is not None:
        print(f"saved current content to {prerestore_path}", file=out)
    print(f"restored {props_path} from {backup_path}", file=out)
    return 0


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Inject or restore the StarlightDjForHam MIDI layout in a "
            "deskHPSDR props file (U9, KD4, KTD12)."
        )
    )
    parser.add_argument("--props", type=Path, required=True, help="path to the deskHPSDR .props file")
    parser.add_argument(
        "--replace", action="store_true",
        help="overwrite conflicting existing entries, after listing them",
    )
    parser.add_argument(
        "--dry-run", action="store_true",
        help="print the lines that would be written; write nothing",
    )
    parser.add_argument(
        "--restore", action="store_true",
        help="restore the latest backup instead of injecting",
    )
    parser.add_argument("--profile", type=Path, default=DEFAULT_PROFILE_PATH)
    parser.add_argument("--functions", type=Path, default=DEFAULT_FUNCTIONS_PATH)
    return parser


def main(
    argv: Sequence[str] | None = None,
    *,
    process_check: Callable[[], bool] | None = None,
    _fail_before_rename: bool = False,
) -> int:
    args = build_arg_parser().parse_args(argv)
    check = process_check if process_check is not None else deskhpsdr_is_running

    if args.restore:
        return run_restore(
            args.props,
            process_check=check,
            profile_path=args.profile,
            functions_path=args.functions,
            _fail_before_rename=_fail_before_rename,
        )

    return run_inject(
        args.props,
        replace=args.replace,
        dry_run=args.dry_run,
        process_check=check,
        profile_path=args.profile,
        functions_path=args.functions,
        _fail_before_rename=_fail_before_rename,
    )


if __name__ == "__main__":
    raise SystemExit(main())
