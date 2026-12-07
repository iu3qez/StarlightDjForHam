"""Tests for tools/profiles/generate.py (U2).

Run with: uv run --with pytest pytest tools -q

generate.py is a standalone PEP 723 script, not a package, so it is imported
by adding its directory to sys.path.
"""

from __future__ import annotations

import copy
import json
import sys
import tomllib
from pathlib import Path

import pytest

TOOLS_PROFILES_DIR = Path(__file__).resolve().parent.parent
REPO_ROOT = TOOLS_PROFILES_DIR.parent.parent
if str(TOOLS_PROFILES_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_PROFILES_DIR))

import generate  # noqa: E402


# ---------------------------------------------------------------------------
# Self-contained fixtures: 12 functions, 14 rows, mirroring the shape of the
# committed profiles.toml without depending on its exact text, so a fault
# test can mutate one field without the whole fixture drifting when the
# committed file changes.
# ---------------------------------------------------------------------------

FUNCTIONS_MD_TEXT = """\
# Functions the console must reach

| Function | Notes |
|---|---|
| VFO | |
| RIT | |
| Transmit power | |
| CW WPM | |
| Filter width | |
| APF | |
| SNB / NB | |
| NR | |
| CW Spot | |
| AGC gain | |
| AGC mode | |
| Break-in | |

Twelve functions.
"""

VALID_PROFILE_TEXT = """\
[global]
device_name = "StarlightDjForHam"
usb_vid = 0x1209
usb_pid = 0x0001
channel = 1
pa5_reserved = true

[global.jog]
smoothing_counts = 4
rest_timeout_ms = 50
arming_count = 2
per_tick_budget = 8
pending_cap = 512
touch_multiplier = 4

[[global.jog.acceleration_bands]]
multiplier = 1

[[global.jog.acceleration_bands]]
multiplier = 2
rising_us = 2500
falling_us = 3000

[[global.jog.acceleration_bands]]
multiplier = 4
rising_us = 1000
falling_us = 1200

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
label = "provisional"
function = "VFO"
kind = "jog"
number = 1
desk_action = "VFO"
thetis_cmd = "ChangeFreqVfoA"
desk_wheel_bands = [
    { value = 1, steps = -1 },
    { value = 127, steps = 1 },
]

[[control]]
source = "jog_b"
label = "provisional"
function = "RIT"
kind = "jog"
number = 2
desk_action = "RIT"
thetis_cmd = "RIT_inc"
desk_wheel_bands = [
    { value = 1, steps = -1 },
    { value = 127, steps = 1 },
]

[[control]]
source = "adc_rank_1"
label = "provisional"
function = "Transmit power"
kind = "pot"
number = 3
desk_action = "TXDRV"
thetis_cmd = "DriveLevel"

[[control]]
source = "adc_rank_2"
label = "provisional"
function = "CW WPM"
kind = "pot"
number = 4
desk_action = "CWKySpd"
thetis_cmd = "CWSpeed"

[[control]]
source = "adc_rank_4"
label = "provisional"
function = "AGC gain"
kind = "pot"
number = 5
desk_action = "AGCGain"
thetis_cmd = "AGCLevel"

[[control]]
source = "button_bit_0"
label = "provisional"
function = "Filter width"
variant = "down"
kind = "button"
number = 10
desk_action = "FL-"
thetis_cmd = "Rx1FilterNarrower"

[[control]]
source = "button_bit_1"
label = "provisional"
function = "Filter width"
variant = "up"
kind = "button"
number = 11
desk_action = "FL+"
thetis_cmd = "Rx1FilterWider"

[[control]]
source = "button_bit_2"
label = "provisional"
function = "APF"
kind = "button"
number = 12
desk_action = "CW-APF"
thetis_cmd = "APF_OnOff"

[[control]]
source = "button_bit_3"
label = "provisional"
function = "SNB / NB"
variant = "SNB"
kind = "button"
number = 13
desk_action = "SNB"
thetis_cmd = "SpectralNoiseBlankerOnOff"

[[control]]
source = "button_bit_4"
label = "provisional"
function = "SNB / NB"
variant = "NB"
kind = "button"
number = 14
desk_action = "NB"
thetis_cmd = "Rx1NoiseBlanker1OnOff"

[[control]]
source = "button_bit_5"
label = "provisional"
function = "NR"
kind = "button"
number = 15
desk_action = "NR"
thetis_cmd = "NoiseReductionOnOff"

[[control]]
source = "button_bit_6"
label = "provisional"
function = "CW Spot"
kind = "button"
number = 16
desk_action = "CW-ZERO"
thetis_cmd = "ZeroBeatPress"

[[control]]
source = "button_bit_7"
label = "provisional"
function = "AGC mode"
kind = "button"
number = 17
desk_action = "AGCT"
thetis_cmd = "AGCModeUp"

[[control]]
source = "button_bit_8"
label = "provisional"
function = "Break-in"
kind = "button"
number = 18
thetis_cmd = "CWBreakIn"
"""


def write_valid_fixture(tmp_path: Path, text: str = VALID_PROFILE_TEXT) -> tuple[Path, Path]:
    profile_path = tmp_path / "profiles.toml"
    functions_path = tmp_path / "functions.md"
    profile_path.write_text(text, encoding="utf-8")
    functions_path.write_text(FUNCTIONS_MD_TEXT, encoding="utf-8")
    return profile_path, functions_path


def load(profile_path: Path, functions_path: Path):
    data = generate.load_profile(profile_path)
    functions = generate.load_functions(functions_path)
    return data, functions


# ---------------------------------------------------------------------------
# Positive case
# ---------------------------------------------------------------------------


def test_complete_layout_validates_with_expected_coverage(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)

    generate.validate_layout(data, functions)  # must not raise

    rows_by_function = generate.group_rows(data)
    coverage = generate.compute_coverage(rows_by_function, functions)

    assert coverage["thetis"]["covered"] == 12
    assert coverage["thetis"]["total"] == 12
    assert coverage["deskhpsdr"]["covered"] == 11
    assert coverage["deskhpsdr"]["total"] == 12
    assert coverage["deskhpsdr"]["missing"] == ["Break-in"]


def test_committed_profile_validates_with_expected_coverage():
    """Integration check against the real, committed profiles.toml and
    docs/functions.md (not the isolated fixture)."""
    profile_path = REPO_ROOT / "profiles.toml"
    functions_path = REPO_ROOT / "docs" / "functions.md"
    data, functions = load(profile_path, functions_path)

    generate.validate_layout(data, functions)

    rows_by_function = generate.group_rows(data)
    coverage = generate.compute_coverage(rows_by_function, functions)

    assert coverage["thetis"]["covered"] == 12
    assert coverage["deskhpsdr"]["covered"] == 11


# ---------------------------------------------------------------------------
# Numbering rejects (KTD6)
# ---------------------------------------------------------------------------


def _mutate_row(data, find_source, **fields):
    data = copy.deepcopy(data)
    for row in data["control"]:
        if row["source"] == find_source:
            row.update(fields)
            return data
    raise KeyError(find_source)


def test_duplicate_number_one_note_one_cc_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)

    # jog_a is a CC (number=1); give button_bit_0 (a note) the same number.
    data = _mutate_row(data, "button_bit_0", number=1)

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    message = str(exc.value)
    assert "jog_a" in message
    assert "button_bit_0" in message


@pytest.mark.parametrize(
    "source, kind, number",
    [
        ("adc_rank_1", "pot", 40),  # CC 40, reserved 32-63
        ("button_bit_0", "button", 40),  # note 40, reserved 32-63
        ("adc_rank_1", "pot", 121),  # CC 121, channel-mode range
    ],
)
def test_reserved_numbers_rejected(tmp_path, source, kind, number):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _mutate_row(data, source, number=number)

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert source in str(exc.value)


def test_button_bit_22_rejected_as_duplicate_of_pb1(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _mutate_row(data, "button_bit_8", source="button_bit_22")

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    message = str(exc.value)
    assert "button_bit_22" in message
    assert "18" in message  # names PB1 at bit 18


def test_pot_on_adc_rank_3_rejected_while_pa5_reserved(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _mutate_row(data, "adc_rank_1", source="adc_rank_3")

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "adc_rank_3" in str(exc.value) or "PA5" in str(exc.value)


# ---------------------------------------------------------------------------
# Night light pot sources
# ---------------------------------------------------------------------------


def _with_light(data, **fields):
    data = copy.deepcopy(data)
    data["global"]["light"].update(fields)
    return data


def test_committed_profile_header_carries_light_ranks(tmp_path):
    data, _ = load(REPO_ROOT / "profiles.toml", REPO_ROOT / "docs" / "functions.md")

    header = generate.render_header(data)

    assert "#define STARLIGHT_LIGHT_HUE_RANK 8\n" in header
    assert "#define STARLIGHT_LIGHT_LEVEL_RANK 9\n" in header


def test_light_source_used_by_a_control_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _with_light(data, hue_source="adc_rank_1")

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "adc_rank_1" in str(exc.value)
    assert "hue_source" in str(exc.value)


def test_light_source_on_reserved_pa5_rank_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _with_light(data, level_source="adc_rank_3")

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "level_source" in str(exc.value)
    assert "PA5" in str(exc.value)


def test_equal_light_sources_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _with_light(data, level_source="adc_rank_8")

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "adc_rank_8" in str(exc.value)


@pytest.mark.parametrize("bad", ["button_bit_4", "jog_a", "adc_rank_0", "adc_rank_10", "rank_8"])
def test_light_source_that_is_not_an_adc_rank_rejected(tmp_path, bad):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _with_light(data, hue_source=bad)

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert bad in str(exc.value)


def test_missing_light_table_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = copy.deepcopy(data)
    del data["global"]["light"]

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "global.light" in str(exc.value)


# ---------------------------------------------------------------------------
# Host command validation
# ---------------------------------------------------------------------------


def test_unknown_desk_action_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _mutate_row(data, "adc_rank_1", desk_action="TX_DRIVE")

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    message = str(exc.value)
    assert "TX_DRIVE" in message


def test_unknown_thetis_cmd_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _mutate_row(data, "adc_rank_1", thetis_cmd="DriveLevelXYZ")

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "DriveLevelXYZ" in str(exc.value)


# ---------------------------------------------------------------------------
# Coverage rules
# ---------------------------------------------------------------------------


def test_function_with_no_row_fails_validation(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)

    # Remove the only row for "NR".
    data = copy.deepcopy(data)
    data["control"] = [r for r in data["control"] if r["function"] != "NR"]

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "NR" in str(exc.value)


def test_snb_present_without_nb_fails_coverage(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)

    # Drop the NB variant row, keep SNB.
    data = copy.deepcopy(data)
    data["control"] = [
        r for r in data["control"]
        if not (r["function"] == "SNB / NB" and r.get("variant") == "NB")
    ]

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    message = str(exc.value)
    assert "SNB / NB" in message


# ---------------------------------------------------------------------------
# Header generation
# ---------------------------------------------------------------------------


def test_header_lists_every_row_and_is_deterministic(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    generate.validate_layout(data, functions)

    header_1 = generate.render_header(data)
    header_2 = generate.render_header(data)

    assert header_1 == header_2  # byte-identical, no timestamps

    for row in data["control"]:
        assert row["source"] in header_1


def test_header_contains_vid_and_product_string(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    generate.validate_layout(data, functions)

    header = generate.render_header(data)

    assert "0x1209" in header
    assert "StarlightDjForHam" in header
    assert "#ifndef" in header and "#define" in header  # header guard
    assert "__TIME__" not in header and "__DATE__" not in header


def test_header_rows_carry_parsed_source_kind_and_index(tmp_path):
    """Each row's source (e.g. "adc_rank_2") is also emitted as a numeric
    source_kind/source_index pair, so app.c does not have to re-parse the
    string at runtime (U-fix5)."""
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    generate.validate_layout(data, functions)

    header = generate.render_header(data)

    assert "starlight_source_kind_t" in header
    assert "STARLIGHT_SOURCE_JOG" in header
    assert "STARLIGHT_SOURCE_ADC_RANK" in header
    assert "STARLIGHT_SOURCE_BUTTON_BIT" in header
    assert "source_kind" in header
    assert "source_index" in header

    # jog_a -> STARLIGHT_SOURCE_JOG index 0; jog_b -> index 1.
    assert '"jog_a", "VFO", STARLIGHT_KIND_JOG, 1, STARLIGHT_SOURCE_JOG, 0' in header
    assert '"jog_b", "RIT", STARLIGHT_KIND_JOG, 2, STARLIGHT_SOURCE_JOG, 1' in header
    # adc_rank_2 -> STARLIGHT_SOURCE_ADC_RANK, index 2 (the stock rank).
    assert "STARLIGHT_SOURCE_ADC_RANK, 2" in header
    # button_bit_8 -> STARLIGHT_SOURCE_BUTTON_BIT, index 8.
    assert "STARLIGHT_SOURCE_BUTTON_BIT, 8" in header


def test_header_source_fields_are_deterministic(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    generate.validate_layout(data, functions)

    header_1 = generate.render_header(data)
    header_2 = generate.render_header(data)

    assert header_1 == header_2  # byte-identical, including the new fields


def test_header_generation_is_byte_identical_across_processes(tmp_path):
    """Determinism at the file level: run the generator's header command
    twice on the same input and diff the bytes."""
    profile_path, functions_path = write_valid_fixture(tmp_path)
    out_1 = tmp_path / "out1" / "control_table.h"
    out_2 = tmp_path / "out2" / "control_table.h"

    rc1 = generate.main([
        "header", "--profile", str(profile_path), "--functions", str(functions_path),
        "--out", str(out_1),
    ])
    rc2 = generate.main([
        "header", "--profile", str(profile_path), "--functions", str(functions_path),
        "--out", str(out_2),
    ])

    assert rc1 == 0
    assert rc2 == 0
    assert out_1.read_bytes() == out_2.read_bytes()


# ---------------------------------------------------------------------------
# JSON intermediate
# ---------------------------------------------------------------------------


def test_json_intermediate_round_trips_rows(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    generate.validate_layout(data, functions)

    text = generate.render_json(data)
    payload = json.loads(text)

    assert len(payload["control"]) == len(data["control"])
    sources = {row["source"] for row in payload["control"]}
    assert "jog_a" in sources
    assert "button_bit_8" in sources


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def test_cli_validate_succeeds_on_valid_fixture(tmp_path, capsys):
    profile_path, functions_path = write_valid_fixture(tmp_path)

    rc = generate.main([
        "validate", "--profile", str(profile_path), "--functions", str(functions_path),
    ])

    out = capsys.readouterr().out
    assert rc == 0
    assert "12/12" in out
    assert "11/12" in out


def test_cli_validate_fails_on_broken_fixture(tmp_path, capsys):
    text = VALID_PROFILE_TEXT.replace('desk_action = "TXDRV"', 'desk_action = "TX_DRIVE"')
    profile_path, functions_path = write_valid_fixture(tmp_path, text=text)

    rc = generate.main([
        "validate", "--profile", str(profile_path), "--functions", str(functions_path),
    ])

    assert rc != 0


def test_load_profile_is_valid_toml(tmp_path):
    profile_path, _ = write_valid_fixture(tmp_path)
    with profile_path.open("rb") as fh:
        raw = tomllib.load(fh)
    assert raw["global"]["device_name"] == "StarlightDjForHam"
    assert len(raw["control"]) == 14


# ---------------------------------------------------------------------------
# Jog touch multiplier
# ---------------------------------------------------------------------------


def _with_jog(data, **fields):
    data = copy.deepcopy(data)
    data["global"]["jog"].update(fields)
    return data


def test_committed_profile_header_carries_touch_multiplier():
    data, _ = load(REPO_ROOT / "profiles.toml", REPO_ROOT / "docs" / "functions.md")

    header = generate.render_header(data)

    assert "#define STARLIGHT_JOG_TOUCH_MULTIPLIER 4\n" in header


def test_missing_touch_multiplier_rejected(tmp_path):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = copy.deepcopy(data)
    del data["global"]["jog"]["touch_multiplier"]

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "touch_multiplier" in str(exc.value)


@pytest.mark.parametrize("bad", [0, 17, 2.5, "4", True])
def test_touch_multiplier_out_of_range_rejected(tmp_path, bad):
    profile_path, functions_path = write_valid_fixture(tmp_path)
    data, functions = load(profile_path, functions_path)
    data = _with_jog(data, touch_multiplier=bad)

    with pytest.raises(generate.ValidationError) as exc:
        generate.validate_layout(data, functions)

    assert "touch_multiplier" in str(exc.value)
