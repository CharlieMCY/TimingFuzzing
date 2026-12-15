"""Checks of the target firmware on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the target and
observer firmware (tests/hwboards.py) and leave both running. The observer
reads the test port PB10 on channel 1 and the marker PB12 on channel 2.
"""

import os

import pytest

from host import openocd
from host.openocd import Probe
from host.protocol import Board, BoardError, unseal
from host.serialport import Port
from host.wirecheck import observer_pins

from hwboards import TARGET_PING, flash_observer, flash_target

pytestmark = pytest.mark.skipif(os.environ.get("BENCH_HW") != "1",
                                reason="set BENCH_HW=1 to use the connected boards")


@pytest.fixture(scope="module")
def boards():
    flash_observer()
    flash_target()
    with Port(os.environ["TGT"], quiet=0.3) as tgt, Port(os.environ["OBS"], quiet=0.3) as obs:
        tgt.cancel_line()
        obs.cancel_line()
        yield Board(tgt), Board(obs)


def test_ping(boards):
    target, _ = boards
    assert target.request("PING", r"T 1 \S+ \d+")[0] == unseal(TARGET_PING)


def test_marker_follows_mark(boards):
    target, observer = boards
    assert observer_pins(observer) == (1, 0)
    for _ in range(3):
        for level in (1, 0):
            target.request(f"MARK {level}", "OK")
            assert observer_pins(observer) == (1, level)


def test_mark_sets_a_level(boards):
    target, observer = boards
    for level in (1, 1, 0, 0):
        target.request(f"MARK {level}", "OK")
        assert observer_pins(observer) == (1, level)


@pytest.mark.parametrize("text, reason", [
    ("MARK 2", "RANGE"), ("MARK 4294967296", "RANGE"), ("MARK x", "UNKNOWN"),
    ("MARK -1", "UNKNOWN"), ("MARK 1 1", "UNKNOWN"), ("mark 1", "UNKNOWN"),
])
def test_bad_mark_changes_nothing(boards, text, reason):
    target, observer = boards
    target.request("MARK 1", "OK")
    with pytest.raises(BoardError) as info:
        target.request(text, "OK")
    assert (info.value.round_id, info.value.reason) == (0, reason)
    assert observer_pins(observer) == (1, 1)
    target.request("MARK 0", "OK")


def test_marker_is_low_after_reset(boards):
    target, observer = boards
    target.request("MARK 1", "OK")
    assert observer_pins(observer) == (1, 1)
    result = openocd.reset(Probe.from_env("TGT"))
    assert result.ok, result.output
    target.port.drain()  # bytes on the line around the reset
    target.port.cancel_line()
    assert observer_pins(observer) == (1, 0)
    assert target.request("PING", r"T 1 \S+ \d+")[0] == unseal(TARGET_PING)
