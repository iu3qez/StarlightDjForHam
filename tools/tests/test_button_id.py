"""Tests for the pure parts of tools/button_id.py (layout lookup, decoding,
grouping). The MIDI port and the prompt loop are not exercised here."""

from __future__ import annotations

import button_id as bid  # noqa: E402  (tools/ on sys.path via conftest.py)


def test_load_layout_maps_buttons_to_notes_and_pots_to_cc(mini_layout):
    profile_path, _ = mini_layout
    layout = bid.load_layout(profile_path)
    assert layout[("note", 10)] == {"source": "button_bit_0", "function": "NR"}
    assert layout[("cc", 3)] == {"source": "adc_rank_1", "function": "Power"}
    assert layout[("cc", 1)]["source"] == "jog_a"
    assert ("cc", 10) not in layout


def test_decode_note_on_off_and_cc():
    assert bid.decode([0x90, 15, 127]) == ("note", 1, 15, 127)
    assert bid.decode([0x90, 15, 0]) == ("note", 1, 15, 0)
    assert bid.decode([0x80, 15, 64]) == ("note", 1, 15, 0)
    assert bid.decode([0xB1, 3, 42]) == ("cc", 2, 3, 42)
    assert bid.decode([0xF8]) is None


def test_summarize_groups_press_and_release(mini_layout):
    layout = bid.load_layout(mini_layout[0])
    groups = bid.summarize([[0x90, 10, 127], [0x80, 10, 0]], layout)
    assert groups == [{"type": "note", "channel": 1, "number": 10, "count": 2,
                       "min": 0, "max": 127, "source": "button_bit_0",
                       "function": "NR"}]


def test_summarize_unknown_number_and_other_messages(mini_layout):
    layout = bid.load_layout(mini_layout[0])
    groups = bid.summarize([[0xB0, 99, 5], [0xF8]], layout)
    assert groups[0]["source"] is None
    assert groups[1] == {"type": "other", "count": 1}


def test_summarize_nothing_received(mini_layout):
    assert bid.summarize([], bid.load_layout(mini_layout[0])) == []
    assert "nothing received" in bid.describe([])
