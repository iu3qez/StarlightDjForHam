"""Tests for the message building and parsing in tools/led_probe.py. They
mirror firmware/probe/probe_proto.c; the MIDI port is not exercised."""

from __future__ import annotations

import pytest

import led_probe as lp  # noqa: E402  (tools/ on sys.path via conftest.py)


@pytest.mark.parametrize("v", [0, 1, 0x0041_0000, 0x8000_0000, 0xFFFF_FFFF, 0x1234_5678])
def test_pack_roundtrip(v):
    b = lp.pack_u32(v)
    assert all(0 <= x <= 0x7F for x in b)
    assert lp.unpack_u32(b) == v


def test_set_words_message_shape():
    m = lp.msg_set_words(2, 1, 0x0041_0000)
    assert m[:5] == [0xF0, 0x7D, 0x01, 2, 1]
    assert m[-1] == 0xF7 and len(m) == 11
    assert lp.unpack_u32(m[5:10]) == 0x0041_0000


@pytest.mark.parametrize("args", [(3, 0, 0), (0, 2, 0), (0, 0, 1 << 32)])
def test_set_words_rejects_out_of_range(args):
    with pytest.raises(ValueError):
        lp.msg_set_words(*args)


def test_phases_range():
    assert lp.msg_phases(3) == [0xF0, 0x7D, 0x02, 3, 0xF7]
    with pytest.raises(ValueError):
        lp.msg_phases(0)


def test_parse_input_and_mcp_replies():
    raw = [0xF0, 0x7D, 0x10, *lp.pack_u32(0xABCD_1234), 0xF7]
    assert lp.parse_reply(raw) == ("input", 0xABCD_1234)
    data = [0xFF, 0x00, 0xA5, 0x5A, 0x12, 0xFE]
    body = [n for b in data for n in (b >> 4, b & 0x0F)]
    assert lp.parse_reply([0xF0, 0x7D, 0x11, *body, 0xF7]) == ("mcp", data)


def test_parse_ignores_other_messages():
    assert lp.parse_reply([0x90, 0x40, 0x7F]) is None
    assert lp.parse_reply([0xF0, 0x00, 0x10, 0, 0, 0, 0, 0, 0xF7]) is None
    assert lp.parse_reply([0xF0, 0x7D, 0x10, 0, 0xF7]) is None


def test_mcp_verdict():
    mcp = [0x00, 0x00, 0xFF, 0x00, 0x00, 0x00]
    assert "consistent with an MCP23S17" in lp.mcp_verdict(mcp, mcp)
    assert "shift-register" in lp.mcp_verdict([0, 0, 0x12, 0, 0, 0x34], [0, 0, 0x16, 0, 0, 0x34])
    assert "no MCP23S17 answer" in lp.mcp_verdict([0] * 6, [0] * 6)
