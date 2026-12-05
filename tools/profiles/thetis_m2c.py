#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = []
# ///
"""Thetis .m2c mapping file generator (U8).

Emits a Midi2Cat mapping file that Thetis's Midi2Cat import dialog can read
directly (Midi2Cat.Data/Database.cs:431-495, ImportMappings /
AddFromImport). One DataTable, named per KTD11, holding one row per
profiles.toml control row.

Reads the layout the same way U2's generator does: by loading
profiles.toml and docs/functions.md through tools/profiles/generate.py's
own functions (load_profile, load_functions, validate_layout), so
validation stays in one place (KTD10). This script does not re-implement
any of the KTD6 numbering rules or the host command tables; it only reads
generate.py's already-validated rows and the THETIS_CATCMD id map it
embeds.

XML shape
---------
Thetis stores its mapping database as one untyped ADO.NET DataSet, written
with `ds.WriteXml(file_name, XmlWriteMode.WriteSchema)`
(Midi2Cat.Data/Database.cs:87, and :402-429 ExportMappings, which is the
closest analogue to what this script produces: a standalone exported file
rather than the live multi-table database). That call writes an inline
`xs:schema` (with `msdata:IsDataSet` and `msdata:PrimaryKey` attributes)
followed by one XML element per DataRow. This module reproduces that
layout by hand, in plain string templates, because this script has no
System.Data / System.Xml available (stdlib Python only, per this unit's
write set) and profiles.toml pulls in no XML library that could otherwise
do ADO.NET-compatible serialization.

The DataTable name can contain characters that are not legal in an XML
element name (our table name has spaces). .NET's XmlConvert.EncodeName
replaces every such character with `_xHHHH_`, its four-digit hex code
point, and Thetis's own DataSet.ReadXml decodes the same way when it
re-reads the table name (this is the standard ADO.NET DataSet XML
round-trip, not something specific to Midi2Cat). encode_xml_name() below
reproduces only the ASCII-relevant subset of that rule: profiles.toml
names (device name, function names, variants) are ASCII by convention in
this repository, so this project does not need the full Unicode NCName
table.

Not verified against a live Thetis/.NET run (no Windows machine in this
loop): the exact optional schema attributes .NET's XmlTextWriter emits
(this module omits msdata:UseCurrentLocale and msdata:MainDataTable,
which are cosmetic and not read by Database.cs), and CRLF vs LF line
endings. This module assumes CRLF, since Thetis is a .NET Framework
Windows Forms application and XmlTextWriter's default NewLineChars is the
platform Environment.NewLine, "\r\n" on Windows. Confirm on the Windows
machine per U8's verification note: import, then Thetis's own File >
Export, then diff.
"""

from __future__ import annotations

import argparse
import importlib.util
import sys
from pathlib import Path
from typing import Any
from xml.sax.saxutils import escape as xml_escape

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent.parent
GENERATE_PATH = SCRIPT_DIR / "generate.py"


def _load_generate_module():
    """Import tools/profiles/generate.py as a module, without editing it.

    generate.py is this repo's single source of truth for profiles.toml
    validation (KTD10) and for the embedded Thetis CatCmd id map. Importing
    it directly (rather than shelling out to `generate.py json`) keeps this
    script a plain function call away from the same validated rows the
    firmware header and the coverage report use, and needs no subprocess.
    """
    spec = importlib.util.spec_from_file_location("starlight_generate", GENERATE_PATH)
    if spec is None or spec.loader is None:
        raise ImportError(f"could not load {GENERATE_PATH}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


generate = _load_generate_module()

# ---------------------------------------------------------------------------
# Table name (KTD11)
# ---------------------------------------------------------------------------

# profiles.toml's [global] table has no version field (only device_name,
# usb_vid, usb_pid, channel, pa5_reserved -- see profiles.toml). KTD11 asks
# for "a version number and no '-'"; this is the first version of the step 1
# table, so the constant is 1. If profiles.toml grows a version field later,
# read it here instead of using this constant.
M2C_TABLE_VERSION = 1


def m2c_table_name(device_name: str) -> str:
    """KTD11: 'StarlightDjForHam step1 v<N>', a version number, no '-', and
    never equal to the device name. Thetis hides '-' names from every
    picker (GetSavedMappings/GetImportedMappings, Database.cs:367-381,
    :446-455) and never overwrites a same-named table on import
    (AddFromImport appends an " Imported on ..." suffix instead,
    Database.cs:457-495), so a name collision with the live device name or
    with another saved mapping would silently rename on import rather than
    fail loudly -- these checks catch the device-name collision case at
    generation time instead."""
    name = f"{device_name} step1 v{M2C_TABLE_VERSION}"
    if "-" in name:
        raise ValueError(f"m2c table name {name!r} contains '-' (KTD11)")
    if name == device_name:
        raise ValueError(f"m2c table name {name!r} must not equal the device name (KTD11)")
    return name


# ---------------------------------------------------------------------------
# Column shape (Midi2Cat.Data/Database.cs, GetTable, :101-123)
# ---------------------------------------------------------------------------

# (column name, XSD type), in the exact order Database.cs.GetTable adds
# them to a freshly created table.
COLUMNS: list[tuple[str, str]] = [
    ("MidiControlId", "xs:int"),
    ("MidiControlName", "xs:string"),
    ("MidiControlType", "xs:int"),
    ("MinValue", "xs:int"),
    ("MaxValue", "xs:int"),
    ("CatCmdId", "xs:int"),
    ("MidiOutCmdDown", "xs:string"),
    ("MidiOutCmdUp", "xs:string"),
    ("MidiOutCmdSetValue", "xs:string"),
]

# ControlType enum, Midi2Cat.Data/Enums.cs:65-73: Unknown=0, Button=1,
# Knob_or_Slider=4, Wheel=5. Values 2 (Toggle) and 3 (Slider) were removed
# upstream; FixUp.FixControlType (Enums.cs:35-44) remaps any row still
# carrying them, so this generator never emits 2 or 3.
CONTROL_TYPE_BY_KIND: dict[str, int] = {
    "jog": 5,      # Wheel
    "pot": 4,      # Knob_or_Slider
    "button": 1,   # Button
}

# MinValue/MaxValue per kind, chosen to match what Thetis's own MIDI-learn
# dialog would record for each kind, given this firmware's message set.
# Learning starts every row at MaxValue=int.MinValue, MinValue=int.MaxValue
# and only ever widens toward an observed data-byte value
# (Midi2Cat.IO/MidiDeviceSetup.cs:230, :362-373: "if (value < currentMinValue)
# ... view["MinValue"] = value", "if (value > currentMaxValue) ...
# view["MaxValue"] = value"). What value a row can observe depends on kind:
#   jog    - R5: only ever emits CC value 1 (anticlockwise) or 127
#            (clockwise), so a learned jog settles at 1..127.
#   pot    - R11: each pot reaches both 0 and 127 across its physical
#            travel, so a learned pot settles at 0..127.
#   button - a note on/off pair. No requirement in the plan fixes this
#            firmware's velocity byte; the standard MIDI convention
#            (note-on velocity 127, note-off velocity 0) gives 0..127, the
#            same full 7-bit range as a pot.
MIN_MAX_BY_KIND: dict[str, tuple[int, int]] = {
    "jog": (1, 127),
    "pot": (0, 127),
    "button": (0, 127),
}


def control_name(row: dict[str, Any]) -> str:
    """MidiControlName: the function name, with the variant in parentheses
    for the two functions profiles.toml splits across two rows (Filter
    width, SNB / NB). This is purely a label Thetis's UI shows
    (MidiDeviceSetup.cs mappingControlNameTB2); Database.cs does not
    otherwise interpret it."""
    name = str(row["function"])
    variant = row.get("variant")
    if variant:
        name = f"{name} ({variant})"
    return name


def build_rows(control_rows: list[dict[str, Any]], catcmd_ids: dict[str, int]) -> list[dict[str, Any]]:
    """One dict per profiles.toml control row, in the same order, holding
    the exact column values render_m2c writes. thetis_cmd and number are
    already validated by generate.validate_layout before this runs."""
    rows: list[dict[str, Any]] = []
    for row in control_rows:
        kind = row["kind"]
        min_value, max_value = MIN_MAX_BY_KIND[kind]
        rows.append(
            {
                "MidiControlId": int(row["number"]),
                "MidiControlName": control_name(row),
                "MidiControlType": CONTROL_TYPE_BY_KIND[kind],
                "MinValue": min_value,
                "MaxValue": max_value,
                "CatCmdId": catcmd_ids[row["thetis_cmd"]],
                "MidiOutCmdDown": "",
                "MidiOutCmdUp": "",
                "MidiOutCmdSetValue": "",
            }
        )
    return rows


# ---------------------------------------------------------------------------
# XML name encoding (.NET XmlConvert.EncodeLocalName, ASCII subset)
# ---------------------------------------------------------------------------


def _is_name_start_char(ch: str) -> bool:
    return ch.isalpha() or ch == "_"


def _is_name_char(ch: str) -> bool:
    return ch.isalnum() or ch in "_-."


def encode_xml_name(name: str) -> str:
    """Reproduce .NET's XmlConvert.EncodeLocalName for the ASCII characters
    this project's names use (letters, digits, spaces). Every character
    that is not legal at its position in an XML NCName is replaced by
    "_xHHHH_", its four-digit uppercase hex code point; a literal
    "_xHHHH_"-shaped run already present in the input has its leading '_'
    escaped to "_x005F_" so decoding stays unambiguous. This is the same
    rule Thetis's own DataSet.ReadXml/WriteXml pair uses for DataTable and
    DataColumn names, so a table name with a space (KTD11:
    "StarlightDjForHam step1 v1") survives export and re-import
    losslessly: XmlConvert.DecodeName reverses this exact substitution."""
    if not name:
        return name
    out: list[str] = []
    i = 0
    n = len(name)
    while i < n:
        ch = name[i]
        valid = _is_name_start_char(ch) if i == 0 else _is_name_char(ch)
        if valid:
            if ch == "_" and name[i : i + 2] == "_x":
                hex_part = name[i + 2 : i + 6]
                if (
                    len(hex_part) == 4
                    and all(c in "0123456789abcdefABCDEF" for c in hex_part)
                    and name[i + 6 : i + 7] == "_"
                ):
                    out.append("_x005F_")
                    i += 1
                    continue
            out.append(ch)
        else:
            out.append(f"_x{ord(ch):04X}_")
        i += 1
    return "".join(out)


# ---------------------------------------------------------------------------
# XML rendering
# ---------------------------------------------------------------------------

ROOT_NAME = "ExportMidi2Cat"  # Database.cs:406, the DataSet name ExportMappings writes.
XML_NS_XS = "http://www.w3.org/2001/XMLSchema"
XML_NS_MSDATA = "urn:schemas-microsoft-com:xml-msdata"
NEWLINE = "\r\n"  # XmlTextWriter default NewLineChars on Windows; see module docstring.
INDENT = "  "


def _line(depth: int, text: str) -> str:
    return f"{INDENT * depth}{text}"


def render_m2c(table_name: str, rows: list[dict[str, Any]]) -> str:
    """Build the full .m2c text: XML declaration, one inline xs:schema
    describing one table (KTD11), then one child element per row."""
    encoded_table = encode_xml_name(table_name)
    lines: list[str] = []
    lines.append('<?xml version="1.0" standalone="yes"?>')
    lines.append(f"<{ROOT_NAME}>")
    lines.append(
        _line(
            1,
            f'<xs:schema id="{ROOT_NAME}" xmlns="" xmlns:xs="{XML_NS_XS}" '
            f'xmlns:msdata="{XML_NS_MSDATA}">',
        )
    )
    lines.append(_line(2, f'<xs:element name="{ROOT_NAME}" msdata:IsDataSet="true">'))
    lines.append(_line(3, "<xs:complexType>"))
    lines.append(_line(4, '<xs:choice minOccurs="0" maxOccurs="unbounded">'))
    lines.append(_line(5, f'<xs:element name="{encoded_table}">'))
    lines.append(_line(6, "<xs:complexType>"))
    lines.append(_line(7, "<xs:sequence>"))
    for col_name, col_type in COLUMNS:
        lines.append(_line(8, f'<xs:element name="{col_name}" type="{col_type}" minOccurs="0" />'))
    lines.append(_line(7, "</xs:sequence>"))
    lines.append(_line(6, "</xs:complexType>"))
    lines.append(_line(5, "</xs:element>"))
    lines.append(_line(4, "</xs:choice>"))
    lines.append(_line(3, "</xs:complexType>"))
    lines.append(_line(3, '<xs:unique name="Constraint1" msdata:PrimaryKey="true">'))
    lines.append(_line(4, f'<xs:selector xpath=".//{encoded_table}" />'))
    lines.append(_line(4, '<xs:field xpath="MidiControlId" />'))
    lines.append(_line(3, "</xs:unique>"))
    lines.append(_line(2, "</xs:element>"))
    lines.append(_line(1, "</xs:schema>"))
    for row in rows:
        lines.append(_line(1, f"<{encoded_table}>"))
        for col_name, _col_type in COLUMNS:
            value = row[col_name]
            if isinstance(value, str) and value == "":
                lines.append(_line(2, f"<{col_name} />"))
            else:
                lines.append(_line(2, f"<{col_name}>{xml_escape(str(value))}</{col_name}>"))
        lines.append(_line(1, f"</{encoded_table}>"))
    lines.append(f"</{ROOT_NAME}>")
    return NEWLINE.join(lines) + NEWLINE


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def generate_m2c(profile_path: Path, functions_path: Path) -> str:
    data = generate.load_profile(profile_path)
    functions = generate.load_functions(functions_path)
    generate.validate_layout(data, functions)  # raises generate.ValidationError

    device_name = data["global"]["device_name"]
    table_name = m2c_table_name(device_name)
    rows = build_rows(data["control"], generate.THETIS_CATCMD)
    return render_m2c(table_name, rows)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Generate the Thetis .m2c mapping file from profiles.toml (U8)"
    )
    parser.add_argument("--profile", type=Path, default=generate.DEFAULT_PROFILE_PATH)
    parser.add_argument("--functions", type=Path, default=generate.DEFAULT_FUNCTIONS_PATH)
    parser.add_argument("--out", type=Path, default=None, help="default: stdout")
    args = parser.parse_args(argv)

    try:
        text = generate_m2c(args.profile, args.functions)
    except generate.ValidationError as exc:
        print(f"profiles.toml is invalid:\n{exc}", file=sys.stderr)
        return 1
    except (OSError, generate.tomllib.TOMLDecodeError) as exc:
        print(f"could not load {args.profile}: {exc}", file=sys.stderr)
        return 1
    except ValueError as exc:
        print(f"could not build the .m2c table: {exc}", file=sys.stderr)
        return 1

    data_bytes = text.encode("utf-8")
    if args.out is None:
        sys.stdout.buffer.write(data_bytes)
    else:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_bytes(data_bytes)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
