"""Checks of the target firmware on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the target firmware
(tests/hwboards.py) and leave it running. The tests of the marker also need the
observer (docs/observer.md): it reads PB10 on channel 1 and the marker PB12 on
channel 2.
"""

import os

import pytest

from host import openocd
from host.campaign import CPU, adapter_of, parse
from host.contracts import CONTRACTS
from host.method import judge
from host.openocd import Probe
from host.protocol import Board, BoardError, unseal
from host.report import FASTER
from host.serialport import Port
from host.wirecheck import observer_pins

from hwboards import TARGET_BUILD, TARGET_PING, flash_observer, flash_target, needs

pytestmark = needs("TGT")


def board_on(port, flash):
    flash()
    with Port(os.environ[port], quiet=0.3) as opened:
        opened.cancel_line()
        yield Board(opened)


@pytest.fixture(scope="module")
def target():
    yield from board_on("TGT", flash_target)


@pytest.fixture(scope="module")
def observer():
    yield from board_on("OBS", flash_observer)


def test_ping(target):
    assert target.request("PING", r"T 1 \S+ \d+")[0] == unseal(TARGET_PING)


@needs("OBS")
def test_marker_follows_mark(target, observer):
    assert observer_pins(observer) == (1, 0)
    for _ in range(3):
        for level in (1, 0):
            target.request(f"MARK {level}", "OK")
            assert observer_pins(observer) == (1, level)


@needs("OBS")
def test_mark_sets_a_level(target, observer):
    for level in (1, 1, 0, 0):
        target.request(f"MARK {level}", "OK")
        assert observer_pins(observer) == (1, level)


@needs("OBS")
@pytest.mark.parametrize("text, reason", [
    ("MARK 2", "RANGE"), ("MARK 4294967296", "RANGE"), ("MARK x", "UNKNOWN"),
    ("MARK -1", "UNKNOWN"), ("MARK 1 1", "UNKNOWN"), ("mark 1", "UNKNOWN"),
])
def test_bad_mark_changes_nothing(target, observer, text, reason):
    target.request("MARK 1", "OK")
    with pytest.raises(BoardError) as info:
        target.request(text, "OK")
    assert (info.value.round_id, info.value.reason) == (0, reason)
    assert observer_pins(observer) == (1, 1)
    target.request("MARK 0", "OK")


@needs("OBS")
def test_marker_is_low_after_reset(target, observer):
    target.request("MARK 1", "OK")
    assert observer_pins(observer) == (1, 1)
    result = openocd.reset(Probe.from_env("TGT"))
    assert result.ok, result.output
    target.port.drain()  # bytes on the line around the reset
    target.port.cancel_line()
    assert observer_pins(observer) == (1, 0)
    assert target.request("PING", r"T 1 \S+ \d+")[0] == unseal(TARGET_PING)


@pytest.mark.parametrize("size", [1, 8])
def test_run_one_request(target, size):
    contract = CONTRACTS[adapter_of(TARGET_BUILD)]
    speed = contract.speeds[0]
    text = target.request(f"RUN {size} {speed} 20000 0:{size}:0", rf"R {size} 1 .*")[0]
    calls, notes = parse([(0, size, 0)], text)
    assert judge(contract, calls, notes, CPU / speed * FASTER) == []
    assert len(notes) == 1


def test_run_keeps_the_gaps(target):
    speed = CONTRACTS[adapter_of(TARGET_BUILD)].speeds[0]
    text = target.request(f"RUN 1 {speed} 20000 0:1:0,0:1:1000000,0:1:1234567", "R 1 3 .*", timeout=3.0)[0]
    calls, _ = parse([(0, 1, 0)] * 3, text)
    for before, call, gap in zip(calls, calls[1:], (1000000, 1234567)):
        assert 0 <= call.t_in - before.t_out - gap < 100


@pytest.mark.parametrize("text, round_id, reason", [
    ("RUN 5 1000000 1000 9:1:0", 5, "RANGE"), ("RUN 5 1000000 1000 0:65:0", 5, "RANGE"),
    ("RUN 5 1000000 1000 0:1", 5, "RANGE"), ("RUN 5 1000000 1000 0:1:0,", 5, "RANGE"),
    ("RUN 5 1000000 1000 " + ",".join(["0:1:0"] * 7), 5, "RANGE"),
    ("RUN 5 1000000 1000001 0:1:0", 5, "RANGE"), ("RUN 0 1000000 1000 0:1:0", 0, "RANGE"),
    ("RUN 5 1000000 1000", 0, "UNKNOWN"),
])
def test_bad_run(target, text, round_id, reason):
    with pytest.raises(BoardError) as info:
        target.request(text, "R .*")
    assert (info.value.round_id, info.value.reason) == (round_id, reason)


def test_reset_request(target):
    target.request("RESET", "OK")
    target.port.drain()  # bytes on the line around the reset
    target.port.cancel_line()
    assert target.request("PING", r"T 1 \S+ \d+")[0] == unseal(TARGET_PING)
