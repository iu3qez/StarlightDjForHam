#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.12"
# dependencies = []
# ///
"""Generator for the StarlightDjForHam layout (U2).

Reads profiles.toml (KD3, R13: one flat layout, one description) and:

  validate  - runs every structural check and prints the coverage report.
  header    - emits a C header of plain constant tables and #defines,
              consumed by the firmware build (KTD10).
  coverage  - prints the per-host coverage report (R17) alone.
  json      - emits the resolved rows as JSON, the input U8 (Thetis .m2c)
              and U9 (deskHPSDR injection) consume.

Coverage is computed against docs/functions.md, which is the reference list
for the function-coverage metric (see that file's own header comment).

Host command tables (deskHPSDR ActionTable short strings, Thetis CatCmd
names and ids) are embedded below from the pinned commits named in the
project plan: deskHPSDR 5d36ec1 (src/actions.c) and Thetis 852bf0e
(Midi2Cat.Data/CatCmdDb.cs). A deskHPSDR or Thetis update means re-extracting
these tables and diffing them against what is embedded here.

Output is deterministic: no timestamps, no environment-dependent content, no
unordered iteration in anything written out. Same profiles.toml in, same
bytes out.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import tomllib
from pathlib import Path
from typing import Any

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent.parent
DEFAULT_PROFILE_PATH = REPO_ROOT / "profiles.toml"
DEFAULT_FUNCTIONS_PATH = REPO_ROOT / "docs" / "functions.md"
DEFAULT_HEADER_PATH = REPO_ROOT / "build" / "gen" / "control_table.h"

# ---------------------------------------------------------------------------
# Numbering rules (KTD6)
# ---------------------------------------------------------------------------

RESERVED_NUMBER_LOW = 32
RESERVED_NUMBER_HIGH = 63
CC_CHANNEL_MODE_LOW = 120
CC_CHANNEL_MODE_HIGH = 127
NUMBER_MIN = 0
NUMBER_MAX = 127

SOURCE_JOG_RE = re.compile(r"^jog_(a|b)$")
SOURCE_ADC_RANK_RE = re.compile(r"^adc_rank_([1-9])$")
SOURCE_BUTTON_BIT_RE = re.compile(r"^button_bit_(\d{1,2})$")

BUTTON_BIT_MIN = 0
BUTTON_BIT_MAX = 23
DUPLICATE_BUTTON_BIT = 22
DUPLICATE_BUTTON_BIT_OF = 18  # PB1

RESERVED_ADC_RANK = 3  # PA5, KTD8

# Night light pots, [global.light]: the two ADC ranks boot mode reads for hue
# and level. Each must be a free ADC rank, distinct from the other.
LIGHT_SOURCE_KEYS = ("hue_source", "level_source")

# Function name that requires both an SNB and an NB row to count as covered.
SNB_NB_FUNCTION = "SNB / NB"
SNB_NB_SNB_VARIANT = "SNB"
SNB_NB_NB_VARIANT = "NB"

# ---------------------------------------------------------------------------
# deskHPSDR ActionTable short strings (column 3), extracted from
# deskHPSDR commit 5d36ec1, src/actions.c, ActionTable[]. Order preserved
# from source; duplicates ("NONE" appears twice) collapsed.
# ---------------------------------------------------------------------------

DESK_ACTIONS = frozenset((
    'NONE', 'A<>B', 'A<B', 'A>B', 'AFGAIN', 'AFGAIN1', 'AFGAIN2', 'AGCT',
    'AGCGain', 'AGCGain1', 'AGCGain2', 'atuwin_ACTION', 'AGC-M', 'ANF',
    'ATTEN', '10', '12', '1240', '136', '144', '15', '160', '17', '20',
    '220', '2300', '30', '8', '40', '430', '6', '60', '70', '80', '902',
    'AIR', 'GEN', 'BND-', 'BND+', 'WWV', 'BSTK-', 'BSTK+', 'BINAURAL',
    'BAND', 'BSTK', 'CAPTURE', 'COMP', 'COMPVAL', 'CTUN', 'CW-APF', 'CWFREQ',
    'CWL', 'CWR', 'CWSPD', 'CWKy', 'CWKyPTT', 'CWKySpd', 'CWSTR', 'CW-ZERO',
    'DIVT', 'DIVG', 'DIVGC', 'DIVGF', 'DIVP', 'DIVPC', 'DIVPF', 'DIV-M',
    'DUP', 'DIGUOFF', 'DIGLOFF', 'DXC-WIN', 'DXC-TEST', 'FL-', 'FL+',
    'FCUTL', 'FCUTH', 'FCUTDEF', 'FSCRN', 'RXFILT', 'FUNC', 'FUNC-',
    'GREYLINE', 'IFSHFT', 'IFSHFT1', 'IFSHFT2', 'IFWIDTH', 'IFWIDTH1',
    'IFWIDTH2', 'LIGAIN', 'LOCKM', 'MAIN-M', 'MEM', 'MICGAIN', 'MNF',
    'MNFC', 'MNFBW', 'MD-', 'MD+', 'MODE', 'MOX', 'MULTI', 'MULTISEL',
    'MULTIBTN', 'MUTE-AUDIO', 'MUTE-RX', 'MUTE-RX1', 'MUTE-RX2', 'NB', 'NR',
    'NOISE-M', '0', '1', '2', '3', '4', '5', '7', '9', 'BS', 'CL', 'DEC',
    'KHZ', 'MHZ', 'EN', 'PAN', 'PAN-', 'PAN+', 'PANH', 'PANL', 'PANS',
    'PRE', 'PS-T', 'PS-M', 'PTT', 'QSPLT', 'RCL0', 'RCL1', 'RCL2', 'RCL3',
    'RCL4', 'RCL5', 'RCL6', 'RCL7', 'RCL8', 'RCL9', 'REPLAY', 'VKEYER',
    'VKREPLAY', 'VKPLAYB', 'VK-PLAY-T1', 'VK-PLAY-T2', 'VK-PLAY-T3',
    'VK-PLAY-T4', 'VK-PLAY-T5', 'VK-PLAY-T6', 'VK-STOP-TX', 'RFGAIN',
    'RFGAIN1', 'RFGAIN2', 'RIT', 'RITCL', 'RITT', 'RIT-', 'RIT+', 'RIT1',
    'RIT2', 'RITST', 'RITXIT', 'RITXTCYC', 'RITXTCLR', 'RSAT', 'RX-M',
    'RX1', 'RX2', 'SAT', 'EXIT', 'SNB', 'SPLIT', 'SQUELCH', 'SQUELCH1',
    'SQUELCH2', 'SWAPRX', 'TBAR1', 'TBAR2', 'TBAR3', 'TBAR4', 'TBAR5',
    'TBAR6', 'TBAR7', 'TBAR8', 'TUNE', 'TUNE-T', 'TUNE-IOB', 'TUNDRV',
    'TUNF', 'TUNM', 'AH4-RUN', 'AH4-BYP', 'TXDRV', '2TONE', 'TX-M', 'VFO',
    'VFO-FIX', 'FREQ', 'STEP-', 'STEP+', 'VFOA', 'VFOB', 'VOX', 'VOXLEV',
    'WFALLH', 'WFALLL', 'XIT', 'XITCL', 'XITT', 'XIT-', 'XIT+', 'ZOOM',
    'ZOOM-', 'ZOOM+', 'XVTR1', 'XVTR2', 'XVTR3', 'XVTR4', 'XVTR5', 'XVTR6',
    'XVTR7', 'XVTR8', 'XVTR9', 'XVTR10', 'TXMON', 'TXMONVOL',
))

# ---------------------------------------------------------------------------
# Thetis CatCmd enum (name -> numeric CatCmdId), extracted from Thetis
# commit 852bf0e, Midi2Cat.Data/CatCmdDb.cs. U8 needs the integer ids for the
# generated .m2c file's CatCmdId column.
# ---------------------------------------------------------------------------

THETIS_CATCMD: dict[str, int] = {
    'None': 0, 'VfoAtoB': 1, 'VfoBtoA': 2, 'VfoSwap': 3, 'SplitOnOff': 4,
    'ZeroBeatPress': 5, 'RitOnOff': 6, 'XitOnOff': 7, 'RIT_clear': 8,
    'XIT_clear': 9, 'MultiRxOnOff': 10, 'VfoSyncOnOff': 11,
    'LockVFOOnOff': 12, 'MOXOnOff': 13, 'VOXOnOff': 14, 'MuteOnOff': 15,
    'Rx1NoiseBlanker1OnOff': 16, 'Rx1Noiseblanker2OnOff': 17,
    'AutoNotchOnOff': 18, 'NoiseReductionOnOff': 19,
    'NoiseReduction2OnOff': 20, 'NoiseReduction3OnOff': 113,
    'NoiseReduction4OnOff': 114, 'NoiseReduction4Amount': 115,
    'BinauralOnOff': 21, 'Rx1FilterWider': 22, 'Rx1FilterNarrower': 23,
    'Rx1ModeNext': 24, 'Rx1ModePrev': 25, 'TuningStepUp': 26,
    'TuningStepDown': 27, 'BandUp': 28, 'BandDown': 29, 'StartOnOff': 30,
    'TunerOnOff': 31, 'CompanderOnOff': 32, 'StereoDiversityOnOff': 33,
    'DEXPOnOff': 34, 'RX2OnOff': 35, 'Rx2PreAmpOnOff': 36,
    'Rx2NoiseBlanker1OnOff': 37, 'Rx2Noiseblanker2OnOff': 38,
    'Rx2BandUp': 39, 'Rx2BandDown': 40, 'RXEQOnOff': 41, 'TXEQOnOff': 42,
    'SquelchOnOff': 43, 'SpectralNoiseBlankerOnOff': 44, 'AGCModeUp': 45,
    'AGCModeDown': 46, 'SpectralNoiseBlankerRx2OnOff': 47,
    'DisplayAverage': 48, 'DisplayPeak': 49, 'DisplayTxFilter': 50,
    'DisplayModeNext': 51, 'DisplayModePrev': 52, 'ZoomInc': 53,
    'ZoomDec': 54, 'QuickModeSave': 55, 'QuickModeRestore': 56,
    'CWXMacro1': 57, 'CWXMacro2': 58, 'CWXMacro3': 59, 'CWXMacro4': 60,
    'CWXMacro5': 61, 'CWXMacro6': 62, 'CWXMacro7': 63, 'CWXMacro8': 64,
    'CWXMacro9': 65, 'CWXStop': 66, 'MONOnOff': 67, 'PanCenter': 68,
    'VACOnOff': 69, 'IQtoVAC': 70, 'IQtoVACRX2': 71, 'VAC2OnOff': 72,
    'CTunOnOff': 73, 'ESCFormOnOff': 74, 'MuteRX2OnOff': 75,
    'TunOnOff': 76, 'TunerBypassOnOff': 77, 'Band160m': 78, 'Band80m': 79,
    'Band60m': 80, 'Band40m': 81, 'Band30m': 82, 'Band20m': 83,
    'Band17m': 84, 'Band15m': 85, 'Band12m': 86, 'Band10m': 87,
    'Band6m': 88, 'Band2m': 89, 'Band160mRX2': 90, 'Band80mRX2': 91,
    'Band60mRX2': 92, 'Band40mRX2': 93, 'Band30mRX2': 94, 'Band20mRX2': 95,
    'Band17mRX2': 96, 'Band15mRX2': 97, 'Band12mRX2': 98, 'Band10mRX2': 99,
    'Band6mRX2': 500, 'Band2mRX2': 501, 'ModeSSB': 502, 'ModeLSB': 503,
    'ModeUSB': 504, 'ModeDSB': 505, 'ModeCW': 506, 'ModeCWL': 507,
    'ModeCWU': 508, 'ModeFM': 509, 'ModeAM': 510, 'ModeDIGU': 511,
    'ModeSPEC': 512, 'ModeDIGL': 513, 'ModeSAM': 514, 'ModeDRM': 515,
    'MoveVFOADown100Khz': 520, 'MoveVFOAUp100Khz': 521,
    'ChangeFreqVfoA': 101, 'ChangeFreqVfoB': 102, 'FilterBandwidth': 103,
    'RIT_inc': 104, 'XIT_inc': 105, 'ZoomSliderInc': 106,
    'FilterHigh': 107, 'FilterLow': 108, 'PanSliderInc': 109,
    'MultiStepVfoA': 110, 'RIT': 201, 'CWBreakIn': 111, 'CWQSK': 112,
    'XIT': 202, 'FilterShift': 203, 'VolumeVfoA': 204, 'VolumeVfoB': 205,
    'RatioMainSubRx': 206, 'PreAmpSettingsKnob': 207, 'CWSpeed': 208,
    'SetAFGain': 209, 'AGCLevel': 210, 'DriveLevel': 211, 'MicGain': 212,
    'DXLevel': 213, 'CPDRLevel': 214, 'VOXGain': 215,
    'DEXPThreshold': 216, 'SquelchControl': 217, 'RX2AGCLevel': 218,
    'TXAFMonitor': 219, 'AGCModeKnob': 220, 'ZoomSliderFix': 221,
    'RX2Volume': 222, 'PanSlider': 223, 'VACGainRX': 224,
    'VACGainTX': 225, 'VAC2GainRX': 226, 'VAC2GainTX': 227,
    'WaterfallLowLimit': 228, 'WaterfallHighLimit': 229, 'RX2Pan': 230,
    'VolumeVfoA_inc': 241, 'VolumeVfoB_inc': 242, 'AGCLevel_inc': 243,
    'RX2AGCLevel_inc': 244, 'CWSpeed_inc': 245, 'APF_OnOff': 246,
    'APFFreq': 247, 'APFBandwidth': 248, 'APFGain': 249,
    'Rx2NoiseReductionOnOff': 250, 'Rx2NoiseReduction2OnOff': 251,
    'Rx2NoiseReduction3OnOff': 309, 'Rx2NoiseReduction4OnOff': 310,
    'Rx2NoiseReduction4Amount': 311, 'MidiMessagesPerTuneStepUp': 252,
    'MidiMessagesPerTuneStepDown': 253, 'MidiMessagesPerTuneStepToggle': 254,
    'DriveLevel_inc': 255, 'LockVFOAOnOff': 256, 'LockVFOBOnOff': 257,
    'DiversityFormOpen': 258, 'DiversityEnable': 259, 'DiversityPhase': 260,
    'DiversityGain': 261, 'DiversityReference': 262, 'DiversitySource': 263,
    'TwoToneOnOff': 264, 'PSOnOff': 265, 'MoveVFOBDown100Khz': 266,
    'MoveVFOBUp100Khz': 267, 'RX2AutoNotchOnOff': 268, 'Rx2ModeNext': 269,
    'Rx2ModePrev': 270, 'Rx2FilterWider': 271, 'Rx2FilterNarrower': 272,
    'RX2AGCModeUp': 273, 'RX2AGCModeDown': 274, 'RX2CTunOnOff': 275,
    'RX2ModeSSB': 276, 'RX2ModeLSB': 277, 'RX2ModeUSB': 278,
    'RX2ModeDSB': 279, 'RX2ModeCW': 280, 'RX2ModeCWL': 281,
    'RX2ModeCWU': 282, 'RX2ModeFM': 283, 'RX2ModeAM': 284,
    'RX2ModeDIGU': 285, 'RX2ModeSPEC': 286, 'RX2ModeDIGL': 287,
    'RX2ModeSAM': 288, 'RX2ModeDRM': 289, 'CloseConsole': 290,
    'ToggleTX': 291, 'RX2AGCModeKnob': 292, 'TUNPowerLevel': 293,
    'RX2SquelchOnOff': 294, 'RX2SquelchControl': 295, 'TXFilterHigh': 296,
    'TXFilterLow': 297, 'ExternalPAOnOff': 298, 'ZoomToBandRecall': 299,
    'ZoomToBandStore': 300, 'RX1AutoAGC': 301, 'RX2AutoAGC': 302,
    'SwapVFOWheels': 303, 'QuickSplitOnOff': 304,
    'QuickSplitOnOffandSplitOnOff': 305, 'QuickPlayOnOff': 306,
    'QuickRecOnOff': 307, 'AudioAmpOnOff': 308, 'APFType_doublepole': 312,
    'APFType_matched': 313, 'APFType_gaussian': 314, 'APFType_biquad': 315,
    'ToggleVFOWheel': 700,
}


class ValidationError(Exception):
    """One or more profiles.toml rows fail a hard rule."""

    def __init__(self, issues: list[str]):
        self.issues = list(issues)
        super().__init__("\n".join(f"- {issue}" for issue in self.issues))


# ---------------------------------------------------------------------------
# Loading
# ---------------------------------------------------------------------------


def load_profile(path: Path) -> dict[str, Any]:
    with path.open("rb") as fh:
        return tomllib.load(fh)


def load_functions(path: Path) -> list[str]:
    """Parse the first markdown table in docs/functions.md and return the
    ordered list of function names (its first column)."""
    lines = path.read_text(encoding="utf-8").splitlines()
    functions: list[str] = []
    in_table = False
    header_seen = False
    for line in lines:
        stripped = line.strip()
        if not stripped.startswith("|"):
            if in_table:
                break
            continue
        in_table = True
        if not header_seen:
            header_seen = True
            continue
        if re.fullmatch(r"\|[\s:|-]+\|?", stripped):
            continue  # the "|---|---|" separator row
        cells = [c.strip() for c in stripped.strip("|").split("|")]
        if not cells or not cells[0]:
            continue
        functions.append(cells[0])
    return functions


# ---------------------------------------------------------------------------
# Grouping and validation
# ---------------------------------------------------------------------------


def group_rows(data: dict[str, Any]) -> dict[str, list[dict[str, Any]]]:
    rows_by_function: dict[str, list[dict[str, Any]]] = {}
    for row in data.get("control", []):
        rows_by_function.setdefault(row["function"], []).append(row)
    return rows_by_function


def _number_kind(row: dict[str, Any]) -> str:
    return "cc" if row.get("kind") in ("jog", "pot") else "note"


def validate_layout(data: dict[str, Any], functions: list[str]) -> None:
    """Raise ValidationError with every issue found, or return silently."""
    issues: list[str] = []
    rows = data.get("control", [])
    global_section = data.get("global", {})
    pa5_reserved = bool(global_section.get("pa5_reserved", False))

    seen_numbers: dict[int, str] = {}
    seen_sources: dict[str, str] = {}

    for row in rows:
        source = row.get("source", "<missing source>")
        kind = row.get("kind")
        number = row.get("number")

        if kind not in ("jog", "pot", "button"):
            issues.append(f"{source}: kind {kind!r} is not one of jog, pot, button")

        # --- source shape and hardware rejects -----------------------
        jog_match = SOURCE_JOG_RE.match(source)
        adc_match = SOURCE_ADC_RANK_RE.match(source)
        button_match = SOURCE_BUTTON_BIT_RE.match(source)

        if jog_match:
            if kind != "jog":
                issues.append(f"{source}: source is a jog but kind is {kind!r}")
        elif adc_match:
            if kind != "pot":
                issues.append(f"{source}: source is an ADC rank but kind is {kind!r}")
            rank = int(adc_match.group(1))
            if rank == RESERVED_ADC_RANK and pa5_reserved:
                issues.append(
                    f"{source}: ADC rank {RESERVED_ADC_RANK} (PA5) is reserved "
                    f"(pa5_reserved = true) and cannot carry a function"
                )
        elif button_match:
            if kind != "button":
                issues.append(f"{source}: source is a button bit but kind is {kind!r}")
            bit = int(button_match.group(1))
            if not (BUTTON_BIT_MIN <= bit <= BUTTON_BIT_MAX):
                issues.append(f"{source}: button bit {bit} is out of range 0-23")
            elif bit == DUPLICATE_BUTTON_BIT:
                issues.append(
                    f"{source}: button image bit {DUPLICATE_BUTTON_BIT} is rejected, "
                    f"it duplicates PB1 at bit {DUPLICATE_BUTTON_BIT_OF}"
                )
        else:
            issues.append(
                f"{source}: not a recognised hardware source "
                f"(expected jog_a, jog_b, adc_rank_1-9 or button_bit_0-23)"
            )

        if source in seen_sources:
            issues.append(f"{source}: hardware source used by more than one row")
        else:
            seen_sources[source] = source

        # --- numbering (KTD6) -----------------------------------------
        if not isinstance(number, int) or isinstance(number, bool):
            issues.append(f"{source}: number {number!r} is not an integer")
        else:
            if not (NUMBER_MIN <= number <= NUMBER_MAX):
                issues.append(f"{source}: number {number} is out of range 0-127")
            if RESERVED_NUMBER_LOW <= number <= RESERVED_NUMBER_HIGH:
                issues.append(
                    f"{source}: number {number} is in the reserved range "
                    f"{RESERVED_NUMBER_LOW}-{RESERVED_NUMBER_HIGH}"
                )
            if _number_kind(row) == "cc" and CC_CHANNEL_MODE_LOW <= number <= CC_CHANNEL_MODE_HIGH:
                issues.append(
                    f"{source}: CC {number} is a channel-mode message "
                    f"({CC_CHANNEL_MODE_LOW}-{CC_CHANNEL_MODE_HIGH}) and is rejected"
                )
            if number in seen_numbers:
                other = seen_numbers[number]
                issues.append(
                    f"number {number} is used by both {other} and {source}"
                )
            else:
                seen_numbers[number] = source

        # --- host command strings ---------------------------------------
        desk_action = row.get("desk_action")
        if desk_action is not None and desk_action not in DESK_ACTIONS:
            issues.append(
                f"{source}: desk_action {desk_action!r} is not a known deskHPSDR "
                f"ActionTable short string"
            )

        thetis_cmd = row.get("thetis_cmd")
        if not thetis_cmd:
            issues.append(f"{source}: thetis_cmd is required (Thetis coverage needs every row bound)")
        elif thetis_cmd not in THETIS_CATCMD:
            issues.append(
                f"{source}: thetis_cmd {thetis_cmd!r} is not a known Thetis CatCmd name"
            )

        function = row.get("function")
        if not function:
            issues.append(f"{source}: function is required")

        if row.get("kind") == "jog":
            bands = row.get("desk_wheel_bands")
            if bands is not None:
                for band in bands:
                    if "value" not in band or "steps" not in band:
                        issues.append(f"{source}: desk_wheel_bands entry {band!r} needs value and steps")

    # --- function coverage: every function needs at least one row -------
    rows_by_function = group_rows(data)
    missing = [fn for fn in functions if fn not in rows_by_function]
    if missing:
        issues.append(
            "no row for function(s): " + ", ".join(repr(fn) for fn in missing)
        )

    snb_nb_rows = rows_by_function.get(SNB_NB_FUNCTION, [])
    if snb_nb_rows:
        variants = {r.get("variant") for r in snb_nb_rows}
        if not {SNB_NB_SNB_VARIANT, SNB_NB_NB_VARIANT} <= variants:
            issues.append(
                f"function {SNB_NB_FUNCTION!r} counts as covered only when both an "
                f"{SNB_NB_SNB_VARIANT} row and an {SNB_NB_NB_VARIANT} row exist "
                f"(found variants {sorted(v for v in variants if v)})"
            )

    issues.extend(_light_issues(global_section, seen_sources, pa5_reserved))
    issues.extend(_touch_issues(global_section))

    if issues:
        raise ValidationError(issues)


def _light_issues(
    global_section: dict[str, Any], control_sources: dict[str, str], pa5_reserved: bool
) -> list[str]:
    """Check [global.light]: two ADC ranks, free of any [[control]] row, not
    the reserved PA5 rank, and not the same rank."""
    light = global_section.get("light")
    if not isinstance(light, dict):
        return ["[global.light] is required (hue_source and level_source)"]
    issues: list[str] = []
    for key in LIGHT_SOURCE_KEYS:
        source = light.get(key)
        adc_match = SOURCE_ADC_RANK_RE.match(source) if isinstance(source, str) else None
        if not adc_match:
            issues.append(f"global.light {key} {source!r} is not an ADC rank (adc_rank_1-9)")
            continue
        if source in control_sources:
            issues.append(f"global.light {key} {source}: also used by a [[control]] row")
        if int(adc_match.group(1)) == RESERVED_ADC_RANK and pa5_reserved:
            issues.append(
                f"global.light {key} {source}: ADC rank {RESERVED_ADC_RANK} (PA5) is reserved "
                f"(pa5_reserved = true)"
            )
    hue, level = (light.get(key) for key in LIGHT_SOURCE_KEYS)
    if hue is not None and hue == level:
        issues.append(f"global.light hue_source and level_source are both {hue}")
    return issues


# A touched jog multiplies each band multiplier by touch_multiplier
# (firmware/lib/jog_accel.c). firmware/lib/app.c asserts the same range.
TOUCH_MULTIPLIER_MAX = 16


def _touch_issues(global_section: dict[str, Any]) -> list[str]:
    """Check [global.jog] touch_multiplier: an integer 1-16."""
    jog = global_section.get("jog", {})
    factor = jog.get("touch_multiplier")
    if factor is None:
        return ["global.jog touch_multiplier is required (1-16)"]
    if isinstance(factor, bool) or not isinstance(factor, int) or not 1 <= factor <= TOUCH_MULTIPLIER_MAX:
        return [f"global.jog touch_multiplier {factor!r} is not an integer 1-{TOUCH_MULTIPLIER_MAX}"]
    return []


# ---------------------------------------------------------------------------
# Coverage (R17)
# ---------------------------------------------------------------------------


def compute_coverage(
    rows_by_function: dict[str, list[dict[str, Any]]], functions: list[str]
) -> dict[str, dict[str, Any]]:
    thetis_covered: list[str] = []
    desk_covered: list[str] = []
    for fn in functions:
        frows = rows_by_function.get(fn, [])
        if frows and all(r.get("thetis_cmd") for r in frows):
            thetis_covered.append(fn)
        if frows and all(r.get("desk_action") for r in frows):
            desk_covered.append(fn)
    total = len(functions)
    return {
        "thetis": {
            "covered": len(thetis_covered),
            "total": total,
            "missing": [fn for fn in functions if fn not in thetis_covered],
        },
        "deskhpsdr": {
            "covered": len(desk_covered),
            "total": total,
            "missing": [fn for fn in functions if fn not in desk_covered],
        },
    }


def render_coverage_report(data: dict[str, Any], functions: list[str]) -> str:
    rows_by_function = group_rows(data)
    coverage = compute_coverage(rows_by_function, functions)
    lines = ["Function coverage (against docs/functions.md):", ""]
    thetis_missing = set(coverage["thetis"]["missing"])
    desk_missing = set(coverage["deskhpsdr"]["missing"])
    for fn in functions:
        thetis_mark = "no " if fn in thetis_missing else "yes"
        desk_mark = "no " if fn in desk_missing else "yes"
        lines.append(f"  {fn:<16} thetis={thetis_mark}  deskhpsdr={desk_mark}")
    lines.append("")
    lines.append(f"Thetis coverage: {coverage['thetis']['covered']}/{coverage['thetis']['total']}")
    lines.append(f"deskHPSDR coverage: {coverage['deskhpsdr']['covered']}/{coverage['deskhpsdr']['total']}")
    if coverage["deskhpsdr"]["missing"]:
        lines.append("deskHPSDR missing: " + ", ".join(coverage["deskhpsdr"]["missing"]))
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------------------
# C header emission
# ---------------------------------------------------------------------------

_KIND_ENUM = {"jog": "STARLIGHT_KIND_JOG", "pot": "STARLIGHT_KIND_POT", "button": "STARLIGHT_KIND_BUTTON"}

_SOURCE_KIND_ENUM = {
    "jog": "STARLIGHT_SOURCE_JOG",
    "adc_rank": "STARLIGHT_SOURCE_ADC_RANK",
    "button_bit": "STARLIGHT_SOURCE_BUTTON_BIT",
}


def _c_string(value: str) -> str:
    escaped = value.replace("\\", "\\\\").replace('"', '\\"')
    return f'"{escaped}"'


def _parse_source(source: str) -> tuple[str, int]:
    """Split a validated source string into (source kind enum constant,
    index), so app.c can read the index as a plain number instead of
    re-parsing "<prefix><decimal>" at runtime.

    jog_a/jog_b -> index 0/1 (matches MIDI_QUEUE_JOG_A/B in midi_queue.h).
    adc_rank_N -> index N, the stock ADC rank 1-9 (app.c still converts it
    to pot_filter's 0-8 rank index itself, as it does today).
    button_bit_N -> index N, the debounce image bit 0-23.
    """
    jog_match = SOURCE_JOG_RE.match(source)
    if jog_match:
        return _SOURCE_KIND_ENUM["jog"], (0 if jog_match.group(1) == "a" else 1)
    adc_match = SOURCE_ADC_RANK_RE.match(source)
    if adc_match:
        return _SOURCE_KIND_ENUM["adc_rank"], int(adc_match.group(1))
    button_match = SOURCE_BUTTON_BIT_RE.match(source)
    if button_match:
        return _SOURCE_KIND_ENUM["button_bit"], int(button_match.group(1))
    raise ValueError(f"{source}: not a recognised hardware source")


def render_header(data: dict[str, Any]) -> str:
    g = data["global"]
    jog = g["jog"]
    pot = g["pot"]
    button = g["button"]
    light = g["light"]
    rows = data["control"]

    rail_clamp_x10 = round(float(pot["rail_clamp_percent"]) * 10)

    lines: list[str] = []
    lines.append("/* Generated by tools/profiles/generate.py from profiles.toml. */")
    lines.append("/* Do not edit by hand: this file is rebuilt on every build. */")
    lines.append("#ifndef STARLIGHT_CONTROL_TABLE_H")
    lines.append("#define STARLIGHT_CONTROL_TABLE_H")
    lines.append("")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append(f"#define STARLIGHT_USB_VID {g['usb_vid']:#06x}")
    lines.append(f"#define STARLIGHT_USB_PID {g['usb_pid']:#06x}")
    lines.append(f"#define STARLIGHT_USB_PRODUCT {_c_string(g['device_name'])}")
    lines.append(f"#define STARLIGHT_MIDI_CHANNEL {int(g['channel'])}")
    lines.append("")
    lines.append(f"#define STARLIGHT_JOG_SMOOTHING_COUNTS {int(jog['smoothing_counts'])}")
    lines.append(f"#define STARLIGHT_JOG_REST_TIMEOUT_MS {int(jog['rest_timeout_ms'])}")
    lines.append(f"#define STARLIGHT_JOG_ARMING_COUNT {int(jog['arming_count'])}")
    lines.append(f"#define STARLIGHT_JOG_PER_TICK_BUDGET {int(jog['per_tick_budget'])}")
    lines.append(f"#define STARLIGHT_JOG_PENDING_CAP {int(jog['pending_cap'])}")
    lines.append(f"#define STARLIGHT_JOG_TOUCH_MULTIPLIER {int(jog['touch_multiplier'])}")
    lines.append("")
    lines.append(f"#define STARLIGHT_POT_HYSTERESIS_COUNTS {int(pot['hysteresis_counts'])}")
    lines.append(f"/* rail_clamp_percent = {pot['rail_clamp_percent']}, x10 to stay integer */")
    lines.append(f"#define STARLIGHT_POT_RAIL_CLAMP_PERCENT_X10 {rail_clamp_x10}")
    lines.append("")
    lines.append(f"#define STARLIGHT_BUTTON_DEBOUNCE_MS {int(button['debounce_ms'])}")
    lines.append("")
    lines.append("/* Night light pots: stock ADC rank 1-9, as source_index below. */")
    lines.append(f"#define STARLIGHT_LIGHT_HUE_RANK {_parse_source(light['hue_source'])[1]}")
    lines.append(f"#define STARLIGHT_LIGHT_LEVEL_RANK {_parse_source(light['level_source'])[1]}")
    lines.append("")
    lines.append("typedef struct {")
    lines.append("    uint8_t multiplier;")
    lines.append("    int32_t rising_us;   /* -1: this band has no rising edge */")
    lines.append("    int32_t falling_us;  /* -1: this band has no falling edge */")
    lines.append("} starlight_jog_accel_band_t;")
    lines.append("")
    lines.append("static const starlight_jog_accel_band_t starlight_jog_accel_bands[] = {")
    for band in jog["acceleration_bands"]:
        rising = int(band["rising_us"]) if "rising_us" in band else -1
        falling = int(band["falling_us"]) if "falling_us" in band else -1
        lines.append(f"    {{ {int(band['multiplier'])}, {rising}, {falling} }},")
    lines.append("};")
    lines.append(f"#define STARLIGHT_JOG_ACCEL_BAND_COUNT {len(jog['acceleration_bands'])}")
    lines.append("")
    lines.append("typedef enum {")
    lines.append("    STARLIGHT_KIND_JOG = 0,")
    lines.append("    STARLIGHT_KIND_POT = 1,")
    lines.append("    STARLIGHT_KIND_BUTTON = 2,")
    lines.append("} starlight_control_kind_t;")
    lines.append("")
    lines.append("/* Parsed source: which hardware input, and its index within it. */")
    lines.append("typedef enum {")
    lines.append("    STARLIGHT_SOURCE_JOG = 0,        /* index 0 = A, 1 = B */")
    lines.append("    STARLIGHT_SOURCE_ADC_RANK = 1,   /* index: stock ADC rank 1-9 */")
    lines.append("    STARLIGHT_SOURCE_BUTTON_BIT = 2, /* index: debounce image bit 0-23 */")
    lines.append("} starlight_source_kind_t;")
    lines.append("")
    lines.append("typedef struct {")
    lines.append("    const char *source;  /* e.g. \"adc_rank_1\", kept for readability */")
    lines.append("    const char *function;")
    lines.append("    starlight_control_kind_t kind;")
    lines.append("    uint8_t number;")
    lines.append("    starlight_source_kind_t source_kind;")
    lines.append("    uint8_t source_index;")
    lines.append("} starlight_control_row_t;")
    lines.append("")
    lines.append("static const starlight_control_row_t starlight_control_rows[] = {")
    for row in rows:
        source_kind, source_index = _parse_source(row["source"])
        lines.append(
            "    { "
            f"{_c_string(row['source'])}, "
            f"{_c_string(row['function'])}, "
            f"{_KIND_ENUM[row['kind']]}, "
            f"{int(row['number'])}, "
            f"{source_kind}, "
            f"{source_index}"
            " },"
        )
    lines.append("};")
    lines.append(f"#define STARLIGHT_CONTROL_ROW_COUNT {len(rows)}")
    lines.append("")
    lines.append("#endif /* STARLIGHT_CONTROL_TABLE_H */")
    lines.append("")
    return "\n".join(lines)


# ---------------------------------------------------------------------------
# JSON intermediate (U8, U9 input)
# ---------------------------------------------------------------------------


def render_json(data: dict[str, Any]) -> str:
    payload = {
        "global": data["global"],
        "control": data["control"],
    }
    return json.dumps(payload, indent=2, sort_keys=True) + "\n"


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def _load(profile_path: Path, functions_path: Path) -> tuple[dict[str, Any], list[str]]:
    data = load_profile(profile_path)
    functions = load_functions(functions_path)
    return data, functions


def _add_common_args(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--profile", type=Path, default=DEFAULT_PROFILE_PATH)
    parser.add_argument("--functions", type=Path, default=DEFAULT_FUNCTIONS_PATH)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate firmware/host artifacts from profiles.toml")
    sub = parser.add_subparsers(dest="command", required=True)

    p_validate = sub.add_parser("validate", help="validate profiles.toml and print coverage")
    _add_common_args(p_validate)

    p_header = sub.add_parser("header", help="emit the firmware C header")
    _add_common_args(p_header)
    p_header.add_argument("--out", type=Path, default=DEFAULT_HEADER_PATH)

    p_coverage = sub.add_parser("coverage", help="print the coverage report")
    _add_common_args(p_coverage)

    p_json = sub.add_parser("json", help="emit the resolved rows as JSON")
    _add_common_args(p_json)
    p_json.add_argument("--out", type=Path, default=None, help="default: stdout")

    args = parser.parse_args(argv)

    try:
        data, functions = _load(args.profile, args.functions)
        validate_layout(data, functions)
    except ValidationError as exc:
        print(f"profiles.toml is invalid:\n{exc}", file=sys.stderr)
        return 1
    except (OSError, tomllib.TOMLDecodeError) as exc:
        print(f"could not load {args.profile}: {exc}", file=sys.stderr)
        return 1

    if args.command in ("validate", "coverage"):
        print(render_coverage_report(data, functions))
        return 0

    if args.command == "header":
        header = render_header(data)
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(header, encoding="utf-8")
        return 0

    if args.command == "json":
        text = render_json(data)
        if args.out is None:
            sys.stdout.write(text)
        else:
            args.out.parent.mkdir(parents=True, exist_ok=True)
            args.out.write_text(text, encoding="utf-8")
        return 0

    parser.error(f"unknown command {args.command!r}")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
