"""Tests for tools/deskhpsdr_inject.py (U9).

Run with: uv run --with pytest pytest tools -q

deskhpsdr_inject.py is a standalone PEP 723 script, not a package, so it is
imported by adding tools/ to sys.path (done in conftest.py).

Every test here works on a copy of a fixture from tools/tests/fixtures/
made in tmp_path (the props_fixture fixture in conftest.py); the committed
fixture files are never written to. No test touches a real deskHPSDR props
file, runs pgrep for real to detect deskhpsdr, or talks to hardware:
process presence is always injected through process_check.
"""

from __future__ import annotations

import io
from pathlib import Path

import deskhpsdr_inject as inj  # noqa: E402


def running() -> bool:
    return True


def not_running() -> bool:
    return False


# ---------------------------------------------------------------------------
# AE4 / R16: refuse while deskhpsdr is running
# ---------------------------------------------------------------------------


def test_ae4_process_running_exits_nonzero_and_leaves_file_byte_identical(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path,
        replace=False,
        dry_run=False,
        process_check=running,
        profile_path=profile_path,
        functions_path=functions_path,
    )

    assert rc != 0
    assert props_path.read_bytes() == before
    # No backup was made either: nothing was touched at all.
    assert list(props_path.parent.glob("*.bak")) == []


# ---------------------------------------------------------------------------
# R16: property_version=3.00 required
# ---------------------------------------------------------------------------


def test_missing_property_version_key_is_refused(props_fixture, mini_layout):
    props_path = props_fixture("no_version.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )

    assert rc != 0
    assert props_path.read_bytes() == before


def test_wrong_property_version_is_refused(props_fixture, mini_layout):
    props_path = props_fixture("wrong_version.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )

    assert rc != 0
    assert props_path.read_bytes() == before


# ---------------------------------------------------------------------------
# KTD12 step 3: content-match conflict check and --replace
# ---------------------------------------------------------------------------


def test_conflicting_entry_aborts_and_names_it(props_fixture, mini_layout):
    props_path = props_fixture("conflict.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout
    err = io.StringIO()

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path, err=err,
    )

    assert rc != 0
    assert props_path.read_bytes() == before  # aborted before any write
    message = err.getvalue()
    assert "midi[16]" in message
    assert "SNB" in message  # the differing existing action, named


def test_conflicting_entry_succeeds_with_replace(props_fixture, mini_layout):
    props_path = props_fixture("conflict.props")
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=True, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )

    assert rc == 0
    text = props_path.read_text(encoding="utf-8")
    assert "midi[16].entry[0].channel[0].action=CW-ZERO" in text
    assert "action=SNB" not in text


# ---------------------------------------------------------------------------
# deskHPSDR's midi[N].entries=0 filler is not a conflict (finding #4)
# ---------------------------------------------------------------------------


def test_entries_zero_filler_is_not_a_conflict_but_real_bindings_are(props_fixture, mini_layout):
    """entries_zero.props is in the shape deskHPSDR's midiSaveState writes:
    midi[1/2/3/4/10/18].entries=0 with no entry[...] keys (unbound numbers,
    some used by this layout, some not), a real binding on midi[16] (a
    number this layout also uses, with a different action: a genuine
    conflict), and a real binding on midi[50] (a number this layout does
    not use, which must survive untouched)."""
    props_path = props_fixture("entries_zero.props")
    profile_path, functions_path = mini_layout
    err = io.StringIO()

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path, err=err,
    )

    # Only the real conflict (midi[16]) is reported; the entries=0 filler on
    # midi[1], midi[3], midi[10] and midi[18] is not.
    assert rc != 0
    message = err.getvalue()
    assert "midi[16]" in message
    assert "midi[1]" not in message
    assert "midi[3]" not in message
    assert "midi[10]" not in message
    assert "midi[18]" not in message

    rc = inj.run_inject(
        props_path, replace=True, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc == 0
    text = props_path.read_text(encoding="utf-8")
    # The filler numbers got the real layout content.
    assert "midi[1].entry[0].channel[0].action=VFO" in text
    # midi[16] was replaced.
    assert "midi[16].entry[0].channel[0].action=CW-ZERO" in text
    assert "action=SNB" not in text
    # midi[50] is outside this layout and is left exactly as it was.
    assert "midi[50].entries=1" in text
    assert "midi[50].entry[0].channel[0].action=SPKR" in text


# ---------------------------------------------------------------------------
# Idempotency: running twice equals running once
# ---------------------------------------------------------------------------


def test_running_twice_gives_the_same_file_as_running_once(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    profile_path, functions_path = mini_layout

    rc1 = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc1 == 0
    once = props_path.read_bytes()

    # Second run: the entries now already match, so no --replace is needed.
    rc2 = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc2 == 0
    twice = props_path.read_bytes()

    assert once == twice
    # Device name was added exactly once, not duplicated on the second run.
    assert twice.decode("utf-8").count("StarlightMiniTest") == 1


# ---------------------------------------------------------------------------
# Re-running inject when nothing changed writes no new backup (finding #5)
# ---------------------------------------------------------------------------


def test_second_identical_inject_writes_no_backup_and_reports_noop(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    profile_path, functions_path = mini_layout

    rc1 = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc1 == 0
    backups_after_first = list(props_path.parent.glob("*.bak"))
    assert len(backups_after_first) == 1

    out = io.StringIO()
    rc2 = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path, out=out,
    )
    assert rc2 == 0
    assert "already injected, nothing written" in out.getvalue()

    backups_after_second = list(props_path.parent.glob("*.bak"))
    assert backups_after_second == backups_after_first  # no new backup


# ---------------------------------------------------------------------------
# --restore
# ---------------------------------------------------------------------------


def test_restore_brings_back_pre_injection_content_byte_for_byte(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    rc_inject = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc_inject == 0
    assert props_path.read_bytes() != before  # sanity: injection changed the file

    rc_restore = inj.run_restore(props_path, process_check=not_running)
    assert rc_restore == 0
    assert props_path.read_bytes() == before


def test_restore_refuses_while_deskhpsdr_is_running(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    profile_path, functions_path = mini_layout
    inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    injected = props_path.read_bytes()

    rc = inj.run_restore(props_path, process_check=running)

    assert rc != 0
    assert props_path.read_bytes() == injected


def test_restore_without_a_backup_fails_cleanly(props_fixture):
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()

    rc = inj.run_restore(props_path, process_check=not_running)

    assert rc != 0
    assert props_path.read_bytes() == before


def test_restore_skips_a_newer_backup_that_already_has_the_layout(props_fixture, mini_layout):
    """inject, inject again, restore -> byte-identical to the pre-injection
    fixture, even when a backup newer than the real pre-injection one
    already contains this layout's generated blocks (finding #5: a stray
    or leftover post-injection backup must not become the restore point)."""
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc == 0
    injected = props_path.read_bytes()

    # A second backup, sorted after the real one by name, that already
    # holds the injected content.
    later_backup = props_path.with_name(f"{props_path.name}.99999999999999999999.bak")
    later_backup.write_bytes(injected)

    rc_restore = inj.run_restore(
        props_path, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc_restore == 0
    assert props_path.read_bytes() == before


def test_restore_saves_current_content_before_overwriting(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    injected = props_path.read_bytes()

    out = io.StringIO()
    rc = inj.run_restore(
        props_path, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path, out=out,
    )
    assert rc == 0
    assert props_path.read_bytes() == before

    prerestore_files = list(props_path.parent.glob("*.prerestore"))
    assert len(prerestore_files) == 1
    assert prerestore_files[0].read_bytes() == injected
    assert str(prerestore_files[0]) in out.getvalue()

    # The .prerestore file is never itself a restore candidate.
    assert inj.find_latest_backup(props_path) != prerestore_files[0]


# ---------------------------------------------------------------------------
# Unrelated keys survive unchanged, in order
# ---------------------------------------------------------------------------


def test_unrelated_keys_survive_unchanged_and_in_order(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc == 0

    lines = props_path.read_text(encoding="utf-8").splitlines()
    unrelated = [
        "property_version=3.00",
        "discovered=0",
        "radio[0].name=TestRadio",
        "radio[0].frequency=14074000",
    ]
    # Every unrelated line is present, and in the same relative order as
    # in the source fixture.
    positions = [lines.index(line) for line in unrelated]
    assert positions == sorted(positions)


# ---------------------------------------------------------------------------
# Interrupted write leaves the original intact
# ---------------------------------------------------------------------------


def test_interrupted_write_before_rename_leaves_original_intact(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
        _fail_before_rename=True,
    )

    assert rc != 0
    assert props_path.read_bytes() == before
    # No leftover temp files either.
    assert list(props_path.parent.glob("*.tmp")) == []


def test_interrupted_restore_leaves_original_intact(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    profile_path, functions_path = mini_layout
    inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    injected = props_path.read_bytes()

    rc = inj.run_restore(props_path, process_check=not_running, _fail_before_rename=True)

    assert rc != 0
    assert props_path.read_bytes() == injected


# ---------------------------------------------------------------------------
# Device name added once, to the first free mididevice[] slot
# ---------------------------------------------------------------------------


def test_device_name_added_to_first_free_slot(props_fixture, mini_layout):
    props_path = props_fixture("base.props")  # slots 0 and 1 are NO_MIDI_DEVICE_FOUND
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc == 0

    lines = props_path.read_text(encoding="utf-8").splitlines()
    assert "mididevice[0].name=StarlightMiniTest" in lines
    assert "mididevice[1].name=NO_MIDI_DEVICE_FOUND" in lines  # untouched


def test_device_name_appended_when_no_mididevice_lines_exist(props_fixture, mini_layout):
    props_path = props_fixture("no_mididevice.props")
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc == 0

    lines = props_path.read_text(encoding="utf-8").splitlines()
    assert "mididevice[0].name=StarlightMiniTest" in lines


# ---------------------------------------------------------------------------
# --dry-run writes nothing
# ---------------------------------------------------------------------------


def test_dry_run_writes_nothing_and_prints_the_lines_it_would_write(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout
    out = io.StringIO()

    rc = inj.run_inject(
        props_path, replace=False, dry_run=True, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path, out=out,
    )

    assert rc == 0
    assert props_path.read_bytes() == before
    assert list(props_path.parent.glob("*.bak")) == []
    assert list(props_path.parent.glob("*.tmp")) == []

    printed = out.getvalue()
    assert "midi[1].entry[0].channel[0].action=VFO" in printed
    assert "midi[1].entry[0].channel[0].rgt1=127" in printed
    assert "mididevice[0].name=StarlightMiniTest" in printed


# ---------------------------------------------------------------------------
# The break-in row (no desk_action) is never injected
# ---------------------------------------------------------------------------


def test_row_with_no_desk_action_is_not_injected(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc == 0

    text = props_path.read_text(encoding="utf-8")
    assert "midi[18]" not in text  # number 18 is the mini layout's break-in row


# ---------------------------------------------------------------------------
# Exact generated content for one jog, one pot and one button
# ---------------------------------------------------------------------------


def test_generated_lines_for_one_jog_one_pot_one_button(props_fixture, mini_layout):
    props_path = props_fixture("base.props")
    profile_path, functions_path = mini_layout

    rc = inj.run_inject(
        props_path, replace=False, dry_run=False, process_check=not_running,
        profile_path=profile_path, functions_path=functions_path,
    )
    assert rc == 0
    lines = set(props_path.read_text(encoding="utf-8").splitlines())

    # jog_a -> VFO, CC 1, channel index 0, wheel bands.
    for expected in (
        "midi[1].entries=1",
        "midi[1].entry[0].channel=0",
        "midi[1].entry[0].channel[0].event=CTRL",
        "midi[1].entry[0].channel[0].type=WHEEL",
        "midi[1].entry[0].channel[0].action=VFO",
        "midi[1].entry[0].channel[0].vfl1=-1",
        "midi[1].entry[0].channel[0].vfl2=-1",
        "midi[1].entry[0].channel[0].fl1=-1",
        "midi[1].entry[0].channel[0].fl2=-1",
        "midi[1].entry[0].channel[0].lft1=1",
        "midi[1].entry[0].channel[0].lft2=1",
        "midi[1].entry[0].channel[0].rgt1=127",
        "midi[1].entry[0].channel[0].rgt2=127",
        "midi[1].entry[0].channel[0].fr1=-1",
        "midi[1].entry[0].channel[0].fr2=-1",
        "midi[1].entry[0].channel[0].vfr1=-1",
        "midi[1].entry[0].channel[0].vfr2=-1",
    ):
        assert expected in lines

    # adc_rank_1 -> Power, CC 3, no wheel-band keys (only written for wheels).
    for expected in (
        "midi[3].entries=1",
        "midi[3].entry[0].channel=0",
        "midi[3].entry[0].channel[0].event=CTRL",
        "midi[3].entry[0].channel[0].type=KNOB/SLIDER",
        "midi[3].entry[0].channel[0].action=TXDRV",
    ):
        assert expected in lines
    assert "midi[3].entry[0].channel[0].vfl1=-1" not in lines

    # button_bit_0 -> NR, note 10.
    for expected in (
        "midi[10].entries=1",
        "midi[10].entry[0].channel=0",
        "midi[10].entry[0].channel[0].event=NOTE",
        "midi[10].entry[0].channel[0].type=KEY",
        "midi[10].entry[0].channel[0].action=NR",
    ):
        assert expected in lines


# ---------------------------------------------------------------------------
# main() / CLI wiring
# ---------------------------------------------------------------------------


def test_main_wires_process_check_and_args(props_fixture, mini_layout, capsys):
    props_path = props_fixture("base.props")
    before = props_path.read_bytes()
    profile_path, functions_path = mini_layout

    rc = inj.main(
        [
            "--props", str(props_path),
            "--profile", str(profile_path),
            "--functions", str(functions_path),
        ],
        process_check=running,
    )

    assert rc != 0
    assert props_path.read_bytes() == before
