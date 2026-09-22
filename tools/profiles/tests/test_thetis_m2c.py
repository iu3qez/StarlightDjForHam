"""Tests for tools/profiles/thetis_m2c.py (U8).

Run with: uv run --with pytest pytest tools -q

thetis_m2c.py is a standalone PEP 723 script, not a package, so it is
imported by adding its directory to sys.path, the same way
test_generate.py imports generate.py.
"""

from __future__ import annotations

import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

TOOLS_PROFILES_DIR = Path(__file__).resolve().parent.parent
REPO_ROOT = TOOLS_PROFILES_DIR.parent.parent
GOLDEN_PATH = Path(__file__).resolve().parent / "golden" / "step1.m2c"
SCRIPT_PATH = TOOLS_PROFILES_DIR / "thetis_m2c.py"

if str(TOOLS_PROFILES_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_PROFILES_DIR))

import thetis_m2c  # noqa: E402
from thetis_m2c import generate  # the imported generate.py module # noqa: E402

XS_NS = "http://www.w3.org/2001/XMLSchema"


def _generate_bytes() -> bytes:
    text = thetis_m2c.generate_m2c(generate.DEFAULT_PROFILE_PATH, generate.DEFAULT_FUNCTIONS_PATH)
    return text.encode("utf-8")


# ---------------------------------------------------------------------------
# Golden file
# ---------------------------------------------------------------------------


def test_matches_golden_file():
    """The output for the committed profiles.toml equals the golden file
    byte for byte. The golden file was written from this implementation's
    own output after a manual check of the XML shape against
    Midi2Cat.Data/Database.cs's GetTable column list (:101-123) and
    against Enums.cs's ControlType values (:65-73): column names, order
    and types; MidiControlType 5/4/1 for jog/pot/button; the encoded table
    name; and the primary-key xs:unique on MidiControlId. It has not been
    verified by importing it into a running Thetis on Windows."""
    generated = _generate_bytes()
    golden = GOLDEN_PATH.read_bytes()
    assert generated == golden


def test_cli_matches_golden_file(tmp_path):
    """`uv run tools/profiles/thetis_m2c.py --out <path>` (invoked here
    with the current interpreter, since the script has no third-party
    dependencies) produces the same bytes as the golden file."""
    out_path = tmp_path / "step1.m2c"
    result = subprocess.run(
        [sys.executable, str(SCRIPT_PATH), "--out", str(out_path)],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
    )
    assert result.returncode == 0, result.stderr
    assert out_path.read_bytes() == GOLDEN_PATH.read_bytes()


# ---------------------------------------------------------------------------
# Determinism
# ---------------------------------------------------------------------------


def test_deterministic_across_two_runs():
    first = _generate_bytes()
    second = _generate_bytes()
    assert first == second


# ---------------------------------------------------------------------------
# MidiControlId
# ---------------------------------------------------------------------------


def test_midi_control_ids_unique_and_equal_row_number():
    data = generate.load_profile(generate.DEFAULT_PROFILE_PATH)
    functions = generate.load_functions(generate.DEFAULT_FUNCTIONS_PATH)
    generate.validate_layout(data, functions)
    rows = thetis_m2c.build_rows(data["control"], generate.THETIS_CATCMD)

    ids = [row["MidiControlId"] for row in rows]
    assert len(ids) == len(set(ids)), "MidiControlId values are not unique"

    expected = [int(control_row["number"]) for control_row in data["control"]]
    assert ids == expected


# ---------------------------------------------------------------------------
# CatCmdId
# ---------------------------------------------------------------------------


def test_every_catcmd_id_resolves_to_a_known_command():
    data = generate.load_profile(generate.DEFAULT_PROFILE_PATH)
    functions = generate.load_functions(generate.DEFAULT_FUNCTIONS_PATH)
    generate.validate_layout(data, functions)
    rows = thetis_m2c.build_rows(data["control"], generate.THETIS_CATCMD)

    known_ids = set(generate.THETIS_CATCMD.values())
    for row in rows:
        assert row["CatCmdId"] in known_ids, row


def test_unknown_thetis_cmd_is_rejected_by_generate_validation():
    """thetis_m2c.py does not re-validate thetis_cmd itself: an unknown
    name is caught by generate.validate_layout before thetis_m2c.py ever
    builds a row (KTD10: validation stays in one place)."""
    data = generate.load_profile(generate.DEFAULT_PROFILE_PATH)
    data["control"][0]["thetis_cmd"] = "NotARealCatCmd"
    functions = generate.load_functions(generate.DEFAULT_FUNCTIONS_PATH)
    with pytest.raises(generate.ValidationError):
        generate.validate_layout(data, functions)


# ---------------------------------------------------------------------------
# Table name (KTD11)
# ---------------------------------------------------------------------------


def test_table_name_has_no_hyphen_and_differs_from_device_name():
    data = generate.load_profile(generate.DEFAULT_PROFILE_PATH)
    device_name = data["global"]["device_name"]
    table_name = thetis_m2c.m2c_table_name(device_name)
    assert "-" not in table_name
    assert table_name != device_name
    assert table_name.startswith(device_name)


def test_m2c_table_name_rejects_a_hyphenated_device_name():
    with pytest.raises(ValueError):
        thetis_m2c.m2c_table_name("Star-light")


# ---------------------------------------------------------------------------
# XML shape
# ---------------------------------------------------------------------------


def test_xml_parses_and_declares_int_columns_as_xs_int():
    generated = _generate_bytes()
    root = ET.fromstring(generated)

    schema = root.find(f"{{{XS_NS}}}schema")
    assert schema is not None, "no inline xs:schema element"

    int_columns = {name for name, xsd_type in thetis_m2c.COLUMNS if xsd_type == "xs:int"}
    string_columns = {name for name, xsd_type in thetis_m2c.COLUMNS if xsd_type == "xs:string"}
    assert int_columns == {"MidiControlId", "MidiControlType", "MinValue", "MaxValue", "CatCmdId"}

    column_elements = schema.findall(f".//{{{XS_NS}}}sequence/{{{XS_NS}}}element")
    declared_types = {el.get("name"): el.get("type") for el in column_elements}

    for name in int_columns:
        assert declared_types[name] == "xs:int", f"{name} not declared xs:int"
    for name in string_columns:
        assert declared_types[name] == "xs:string", f"{name} not declared xs:string"


def test_xml_has_one_row_per_control_row_under_the_encoded_table_name():
    data = generate.load_profile(generate.DEFAULT_PROFILE_PATH)
    generated = _generate_bytes()
    root = ET.fromstring(generated)

    device_name = data["global"]["device_name"]
    table_name = thetis_m2c.m2c_table_name(device_name)
    encoded = thetis_m2c.encode_xml_name(table_name)

    row_elements = [child for child in root if child.tag == encoded]
    assert len(row_elements) == len(data["control"])


def test_xml_row_values_round_trip_for_first_row():
    data = generate.load_profile(generate.DEFAULT_PROFILE_PATH)
    functions = generate.load_functions(generate.DEFAULT_FUNCTIONS_PATH)
    generate.validate_layout(data, functions)
    expected_rows = thetis_m2c.build_rows(data["control"], generate.THETIS_CATCMD)

    generated = _generate_bytes()
    root = ET.fromstring(generated)
    device_name = data["global"]["device_name"]
    encoded = thetis_m2c.encode_xml_name(thetis_m2c.m2c_table_name(device_name))
    first_row_el = next(child for child in root if child.tag == encoded)

    first_expected = expected_rows[0]
    assert int(first_row_el.find("MidiControlId").text) == first_expected["MidiControlId"]
    assert first_row_el.find("MidiControlName").text == first_expected["MidiControlName"]
    assert int(first_row_el.find("MidiControlType").text) == first_expected["MidiControlType"]
    assert int(first_row_el.find("MinValue").text) == first_expected["MinValue"]
    assert int(first_row_el.find("MaxValue").text) == first_expected["MaxValue"]
    assert int(first_row_el.find("CatCmdId").text) == first_expected["CatCmdId"]
    # empty string columns self-close, so ElementTree gives back None text.
    assert first_row_el.find("MidiOutCmdDown").text is None
    assert first_row_el.find("MidiOutCmdUp").text is None
    assert first_row_el.find("MidiOutCmdSetValue").text is None


# ---------------------------------------------------------------------------
# Control type and min/max mapping (documented choice, tested directly)
# ---------------------------------------------------------------------------


@pytest.mark.parametrize(
    "kind,expected_type,expected_min,expected_max",
    [
        ("jog", 5, 1, 127),
        ("pot", 4, 0, 127),
        ("button", 1, 0, 127),
    ],
)
def test_control_type_and_min_max_by_kind(kind, expected_type, expected_min, expected_max):
    assert thetis_m2c.CONTROL_TYPE_BY_KIND[kind] == expected_type
    assert thetis_m2c.MIN_MAX_BY_KIND[kind] == (expected_min, expected_max)


# ---------------------------------------------------------------------------
# encode_xml_name
# ---------------------------------------------------------------------------


def test_encode_xml_name_escapes_spaces():
    assert thetis_m2c.encode_xml_name("StarlightDjForHam step1 v1") == (
        "StarlightDjForHam_x0020_step1_x0020_v1"
    )


def test_encode_xml_name_leaves_plain_identifiers_untouched():
    assert thetis_m2c.encode_xml_name("MidiControlId") == "MidiControlId"


def test_encode_xml_name_escapes_a_literal_escape_looking_run():
    # "_x0041_" looks like an already-encoded 'A'; encoding it again must
    # not collide with a real encoded space, so its leading '_' is escaped.
    encoded = thetis_m2c.encode_xml_name("a_x0041_b")
    assert encoded == "a_x005F_x0041_b"
