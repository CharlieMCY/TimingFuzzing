"""Tests of the calibration of the alignment on constructed rounds (docs/alignment.md)."""

import json

from host import calibrate
from host.wire import DIGITS, MARKER


def text_of(ticks):
    """The edge times as the observer sends them."""
    text, last = "", 0
    for tick in ticks:
        value, last = tick - last, tick
        while True:
            part, value = value & 31, value >> 5
            text += DIGITS[part | (32 if value else 0)]
            if not value:
                break
    return text


def round_of(cycles, ticks):
    channels = [None] * 4
    channels[MARKER - 1] = [0, 0, 0, text_of(ticks)]
    return {"hz": 80000000, "first": [cycle - 2 for cycle in cycles], "between": [4] * len(cycles),
            "capture": {"hz": 16000000, "channels": channels}}


def test_the_points_of_a_round_are_the_middles_of_the_readings():
    ticks, cycles, bounds = calibrate.points_of(round_of([1000, 1500, 9000, 9500], [200, 300, 1800, 1900]))
    assert (ticks, cycles, bounds) == ([200, 300, 1800, 1900], [1000, 1500, 9000, 9500], [2, 2, 2, 2])


def test_two_counters_at_one_rate_need_no_ratio(tmp_path, capsys):
    cycles = [1000, 1500, 90000, 90500, 4000000, 4000640, 9000000, 9001000]
    path = tmp_path / "rounds.jsonl"
    path.write_text(json.dumps(round_of(cycles, [cycle // 5 for cycle in cycles])) + "\n")
    calibrate.report([str(path)])
    lines = capsys.readouterr().out.splitlines()
    assert lines[0] == "rounds: 1, of which 0 without a usable capture"
    assert lines[1] == "cycles between the two readings of an edge: 4 to 4" and lines[-1] == "ratio: 0.000000%"


def test_a_counter_that_changes_its_rate_needs_a_ratio(tmp_path, capsys):
    cycles = [1000, 1500, 90000, 90500, 4000000, 4000640, 9000000, 9001000]
    ticks = [cycle // 5 if cycle < 4000000 else 800000 + (cycle - 4000000) * 1001 // 5000 for cycle in cycles]
    path = tmp_path / "rounds.jsonl"
    path.write_text(json.dumps(round_of(cycles, ticks)) + "\n")
    calibrate.report([str(path)])
    assert float(capsys.readouterr().out.splitlines()[-1].removeprefix("ratio: ").removesuffix("%")) > 0.01
