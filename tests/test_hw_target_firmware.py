"""Checks of the target firmware on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the target firmware
(tests/hwboards.py) and leave it running. The tests of the marker also need the
observer (docs/observer.md): it reads PB10 on channel 1 and the marker PB12 on
channel 2.
"""

import os

import pytest

from host import openocd
from host.campaign import adapter_of
from host.contracts import CONTRACTS
from host.method import CALLBACK, IN_CALLBACK, MAIN, MASKED, by_model, judge
from host.openocd import Probe
from host.protocol import Board, BoardError, unseal
from host.rounds import CPU, parse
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
    assert target.request("PING", r"T 2 \S+ \d+")[0] == unseal(TARGET_PING)


@needs("OBS")
def test_marker_follows_mark(target, observer):
    assert observer_pins(observer)[:2] == (1, 0)
    for _ in range(3):
        for level in (1, 0):
            target.request(f"MARK {level}", "OK")
            assert observer_pins(observer)[:2] == (1, level)


@needs("OBS")
def test_mark_sets_a_level(target, observer):
    for level in (1, 1, 0, 0):
        target.request(f"MARK {level}", "OK")
        assert observer_pins(observer)[:2] == (1, level)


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
    assert observer_pins(observer)[:2] == (1, 1)
    target.request("MARK 0", "OK")


@needs("OBS")
def test_marker_is_low_after_reset(target, observer):
    target.request("MARK 1", "OK")
    assert observer_pins(observer)[:2] == (1, 1)
    result = openocd.reset(Probe.from_env("TGT"))
    assert result.ok, result.output
    target.port.drain()  # bytes on the line around the reset
    target.port.cancel_line()
    assert observer_pins(observer)[:2] == (1, 0)
    assert target.request("PING", r"T 2 \S+ \d+")[0] == unseal(TARGET_PING)


@pytest.mark.parametrize("size", [1, 8, 256])
def test_run_one_request(target, size):
    contract = CONTRACTS[adapter_of(TARGET_BUILD)]
    speed = contract.speeds[0]
    text = target.request(f"RUN {size} {speed} 60000 0:{size}:0:0", rf"R {size} 1 .*")[0]
    calls, notes = parse([(0, size, 0, 0)], text)
    assert judge(contract, calls, notes, lambda facts: by_model(facts, CPU / speed)) == []
    assert len(notes) == 1


def test_run_keeps_the_gaps(target):
    speed = CONTRACTS[adapter_of(TARGET_BUILD)].speeds[0]
    text = target.request(f"RUN 1 {speed} 20000 0:1:0:0,0:1:1000000:0,0:1:1234567:0", "R 1 3 .*", timeout=3.0)[0]
    calls, _ = parse([(0, 1, 0, 0)] * 3, text)
    for before, call, gap in zip(calls, calls[1:], (1000000, 1234567)):
        assert 0 <= call.t_in - before.t_out - gap < 100


def test_a_call_in_a_callback(target):
    """The second request is made in the callback of the first, the third in that of the second, 500 cycles later."""
    speed = CONTRACTS[adapter_of(TARGET_BUILD)].speeds[0]
    text = target.request(f"RUN 2 {speed} 20000 0:4:0:0,0:3:0:c,0:2:500:c", "R 2 3 .*", timeout=3.0)[0]
    calls, notes = parse([(0, 4, 0, 0), (0, 3, 0, IN_CALLBACK), (0, 2, 500, IN_CALLBACK)], text)
    assert [(c.rc, c.place, c.inside) for c in calls] == [(0, MAIN, None), (0, CALLBACK, None), (0, CALLBACK, None)]
    assert len(notes) == 3
    assert 0 <= calls[1].t_in - notes[0].t < 300 and 500 <= calls[2].t_in - notes[1].t < 800


def test_without_a_callback_the_main_program_makes_the_call(target):
    """Nothing is open after the first request has ended: the third call waits for the settle time."""
    speed = CONTRACTS[adapter_of(TARGET_BUILD)].speeds[0]
    text = target.request(f"RUN 3 {speed} 5000 0:1:0:0,0:1:1000000:0,0:1:0:c,0:1:0:c", "R 3 4 .*", timeout=3.0)[0]
    steps = [(0, 1, 0, 0), (0, 1, 1000000, 0), (0, 1, 0, IN_CALLBACK), (0, 1, 0, IN_CALLBACK)]
    assert [c.place for c in parse(steps, text)[0]] == [MAIN, MAIN, CALLBACK, CALLBACK]
    text = target.request(f"RUN 4 {speed} 5000 0:1:0:0,1:0:1000000:0,0:1:0:c", "R 4 3 .*", timeout=3.0)[0]
    calls, notes = parse([(0, 1, 0, 0), (1, 0, 1000000, 0), (0, 1, 0, IN_CALLBACK)], text)
    if not any(calls[1].t_in <= n.t <= calls[2].t_in for n in notes):      # a driver whose stop then reports nothing
        assert calls[2].place == MAIN and 400000 <= calls[2].t_in - calls[1].t_out < 400500


def test_no_callback_comes_while_interrupts_are_masked(target):
    speed = CONTRACTS[adapter_of(TARGET_BUILD)].speeds[0]
    text = target.request(f"RUN 5 {speed} 20000 0:1:0:0,0:1:1000000:999000", "R 5 2 .*", timeout=3.0)[0]
    calls, notes = parse([(0, 1, 0, 0), (0, 1, 1000000, 999000)], text)
    assert calls[1].place == MASKED and 0 <= calls[1].t_in - calls[0].t_out - 1000000 < 100
    assert not any(calls[0].t_out + 2000 < n.t < calls[1].t_out for n in notes) and notes


@pytest.mark.parametrize("text, round_id, reason", [
    ("RUN 5 1000000 1000 9:1:0:0", 5, "RANGE"), ("RUN 5 1000000 1000 0:257:0:0", 5, "RANGE"),
    ("RUN 5 1000000 1000 0:1:0", 5, "RANGE"), ("RUN 5 1000000 1000 0:1:0:0,", 5, "RANGE"),
    ("RUN 5 1000000 1000 " + ",".join(["0:1:0:0"] * 10), 5, "RANGE"),
    ("RUN 5 1000000 1000 0:1:0:c", 5, "RANGE"), ("RUN 5 1000000 1000 0:1:0:0,0:1:100:101", 5, "RANGE"),
    ("RUN 5 1000000 1000001 0:1:0:0", 5, "RANGE"), ("RUN 0 1000000 1000 0:1:0:0", 0, "RANGE"),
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
    assert target.request("PING", r"T 2 \S+ \d+")[0] == unseal(TARGET_PING)
