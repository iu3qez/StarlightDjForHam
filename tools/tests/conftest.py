"""Shared fixtures for tools/tests (U9: tools/deskhpsdr_inject.py).

The mini layout below is self-contained: it does not depend on the
committed profiles.toml or docs/functions.md, so a change to either does
not silently change what these tests exercise. It mirrors the shape of the
real layout (one jog, one pot, three buttons, one of them with no
desk_action, like the real break-in row) while keeping numbers small and
easy to reason about in assertions.

number 16 (button_bit_1 / "CW Spot") is deliberately the same number the
real, committed profiles.toml uses for CW Spot (also a button/NOTE entry),
so the "differs on CC 16" scenario named in the plan lines up with a real
row, even though deskHPSDR itself calls that slot "midi[16]" regardless of
whether it holds a CC or a NOTE.
"""

from __future__ import annotations

import shutil
import sys
from pathlib import Path

import pytest

TOOLS_DIR = Path(__file__).resolve().parent.parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

FIXTURES_DIR = Path(__file__).resolve().parent / "fixtures"

MINI_PROFILE_TOML = """\
[global]
device_name = "StarlightMiniTest"
usb_vid = 0x1209
usb_pid = 0x0001
channel = 1
pa5_reserved = false

[global.jog]
smoothing_counts = 4
rest_timeout_ms = 50
arming_count = 2
per_tick_budget = 8
pending_cap = 512
touch_multiplier = 4

[[global.jog.acceleration_bands]]
multiplier = 1

[global.pot]
hysteresis_counts = 256
rail_clamp_percent = 1.5

[global.button]
debounce_ms = 20

[global.light]
hue_source = "adc_rank_8"
level_source = "adc_rank_9"

[[control]]
source = "jog_a"
function = "VFO"
kind = "jog"
number = 1
desk_action = "VFO"
thetis_cmd = "ChangeFreqVfoA"

[[control]]
source = "adc_rank_1"
function = "Power"
kind = "pot"
number = 3
desk_action = "TXDRV"
thetis_cmd = "DriveLevel"

[[control]]
source = "button_bit_0"
function = "NR"
kind = "button"
number = 10
desk_action = "NR"
thetis_cmd = "NoiseReductionOnOff"

[[control]]
source = "button_bit_1"
function = "CW Spot"
kind = "button"
number = 16
desk_action = "CW-ZERO"
thetis_cmd = "ZeroBeatPress"

[[control]]
source = "button_bit_2"
function = "Break-in"
kind = "button"
number = 18
thetis_cmd = "CWBreakIn"
"""

MINI_FUNCTIONS_MD = """\
# Functions

| Function | Notes |
|---|---|
| VFO | |
| Power | |
| NR | |
| CW Spot | |
| Break-in | |
"""


@pytest.fixture()
def mini_layout(tmp_path: Path) -> tuple[Path, Path]:
    """Writes the mini profiles.toml / functions.md into tmp_path and
    returns (profile_path, functions_path)."""
    profile_path = tmp_path / "mini_profiles.toml"
    functions_path = tmp_path / "mini_functions.md"
    profile_path.write_text(MINI_PROFILE_TOML, encoding="utf-8")
    functions_path.write_text(MINI_FUNCTIONS_MD, encoding="utf-8")
    return profile_path, functions_path


@pytest.fixture()
def props_fixture(tmp_path: Path):
    """Copies a named fixture from tools/tests/fixtures/ into tmp_path and
    returns the copy's path. Tests always operate on this copy, never on
    the committed fixture file."""

    def _copy(name: str, dest_name: str = "radio.props") -> Path:
        source = FIXTURES_DIR / name
        dest = tmp_path / dest_name
        shutil.copyfile(source, dest)
        return dest

    return _copy
