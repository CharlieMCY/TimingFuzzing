"""Checks of the capture with both boards on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`, with the wires of README
Section 1.2 in place. The tests flash both boards (tests/hwboards.py):
the target gets the build TGT_BUILD, whose driver needs a `signal` entry in
contracts/drivers.json.
"""

import os
import random
import time

import pytest

from host.campaign import adapter_of
from host.contracts import CONTRACTS
from host.protocol import Board, BoardError
from host.rounds import CPU, Seen, parse, signal_of, value_of
from host.serialport import Port
from host.wire import MARKER, Observer, edges, lines_of

from hwboards import TARGET_BUILD, flash_observer, flash_target, needs

pytestmark = [needs("TGT"), needs("OBS")]
DRIVER = adapter_of(TARGET_BUILD)


@pytest.fixture(scope="module")
def target():
    flash_target()
    with Port(os.environ["TGT"], quiet=0.3) as port:
        port.cancel_line()
        yield Board(port)


@pytest.fixture(scope="module")
def observer():
    flash_observer()
    observer = Observer(os.environ["OBS"])
    yield observer
    observer.close()


def test_a_capture_without_edges(target, observer):
    observer.arm(1, {1: 1, 2: 0})
    capture = observer.read(1, [1, 2])
    assert capture == {"hz": 16000000, "channels": [[0, 1, 1, ""], [0, 0, 0, ""], None, None]}
    assert observer.read(1, [1, 2]) == capture              # a capture can be read again
    assert observer.read(1, [2]) == {"hz": 16000000, "channels": [None, [0, 0, 0, ""], None, None]}


def test_only_the_named_channels_are_captured(target, observer):
    observer.arm(4, {MARKER: 0})
    target.request("MARK 1", "OK")
    target.request("MARK 0", "OK")
    assert len(edges(observer.read(4, [MARKER])["channels"][MARKER - 1])[1]) == 2
    for channel in (1, 3, 4):
        with pytest.raises(BoardError) as info:
            observer.read(4, [channel])
        assert (info.value.round_id, info.value.reason) == (4, "STATE")


@pytest.mark.parametrize("pause", [0.0, 1.0])
def test_the_marker_is_captured_with_its_time(target, observer, pause):
    """One second is 244 periods of the observer's 16-bit counter."""
    observer.arm(2, {1: 1, MARKER: 0})
    target.request("MARK 1", "OK")
    start = time.monotonic()
    time.sleep(pause)
    target.request("MARK 0", "OK")
    taken = time.monotonic() - start
    capture = observer.read(2, [1, 2])
    assert edges(capture["channels"][0]) == (1, [])
    level, ticks = edges(capture["channels"][MARKER - 1])
    assert level == 0 and len(ticks) == 2
    assert pause <= (ticks[1] - ticks[0]) / capture["hz"] <= taken + 0.05


@pytest.mark.parametrize("text, round_id, reason", [
    ("ARM 0 1:1", 0, "RANGE"), ("ARM x 1:1", 0, "UNKNOWN"), ("ARM", 0, "UNKNOWN"), ("ARM 5", 0, "UNKNOWN"),
    ("ARM 5 1", 5, "UNKNOWN"), ("ARM 5 0:1", 5, "RANGE"), ("ARM 5 1:1 5:0", 5, "RANGE"), ("ARM 5 1:2", 5, "RANGE"),
    ("ARM 5 1:x", 5, "UNKNOWN"), ("GET 9 1 0 8", 9, "STATE"),
    ("GET 3 5 0 8", 3, "RANGE"), ("GET 3 0 0 8", 3, "RANGE"), ("GET 3 1 1 8", 3, "RANGE"), ("GET 3 1 0", 0, "UNKNOWN"),
    ("GET 3 1 0 0", 3, "RANGE"), ("GET 3 1 0 257", 3, "RANGE"),
    ("GET 3 3 0 8", 3, "STATE"),
])
def test_bad_requests_of_the_capture(observer, text, round_id, reason):
    observer.arm(3, {1: 1, 2: 0})
    with pytest.raises(BoardError) as info:
        observer.board.request(text, "[AD] .*")
    assert (info.value.round_id, info.value.reason) == (round_id, reason)


@pytest.mark.skipif(signal_of(DRIVER) is None, reason=f"no signal entry for {DRIVER}")
@pytest.mark.parametrize("speed", CONTRACTS[DRIVER].speeds)
@pytest.mark.parametrize("sizes", [(1, 1), (8, 3), (256, 256)])
def test_a_round_shows_its_data_on_the_line(target, observer, speed, sizes):
    """Requests far apart: every data unit is on the line, in its request, and
    the capture raises no alarm."""
    contract = CONTRACTS[DRIVER]
    clock = CPU / speed
    apart = round(1.2 * clock * contract.duration(sizes[0])) + CPU // 1000
    steps = [(0, sizes[0], 0, 0), (0, sizes[1], apart, 0), (0, 8, apart, 0)]
    number = 100 + sum(sizes)
    request = f"RUN {number} {speed} 20000 " + ",".join(":".join(map(str, step)) for step in steps)
    observer.arm(number, lines_of(signal_of(DRIVER)))
    reply = target.request(request, rf"R {number} 3 .*", timeout=3.0)[0]
    seen = Seen(contract, signal_of(DRIVER), {"speed": speed, "steps": steps, "reply": reply,
                                              "wire": observer.read(number, lines_of(signal_of(DRIVER)))})
    assert seen.trouble is None
    assert [(unit.owner, unit.place) for unit in seen.line] == [(i, n) for i, size in enumerate((*sizes, 8)) for n in range(size)]
    assert len(seen.units) == sum(sizes) + 8
    assert seen.judge("wire") == [] and seen.judge("model") == [] and seen.judge("reports") == []
    frame = signal_of(DRIVER)["frame"] * round(clock)       # the peripheral makes a bit from whole cycles
    for call in seen.calls:                                 # the line starts with the call and ends before the report
        mine = [unit for unit in seen.line if unit.owner == call.i]
        begin, first, end, last = mine[0].begin, mine[0].margin, mine[-1].end, mine[-1].margin
        assert first < 30 and call.t_in <= begin <= call.t_in + 100 * clock
        assert any(note.owner in (None, call.i) and end - last <= note.t <= end + 100 * clock
                   for note in seen.notes)
        for unit in mine:                                   # every unit is where the bit clock puts it
            assert abs(unit.begin - begin - frame * unit.place) <= unit.margin + first


def changes(values):
    """Edges of a line that sends the bytes as frames of 8 bits without parity."""
    levels = [1] + [bit for value in values for bit in (0, *(value >> n & 1 for n in range(8)), 1)]
    return sum(a != b for a, b in zip(levels, levels[1:]))


@pytest.mark.skipif((signal_of(DRIVER) or {}).get("code") != "uart" or signal_of(DRIVER).get("bits", 8) != 8,
                    reason=f"{DRIVER} sends no plain UART frames")
def test_edges_close_together_are_stored(target, observer):
    """Frames at 2.5 MHz put the edges of the line 32 cycles apart, 6.4 ticks,
    and a second call moves the marker at some moment among them: no edge of
    either is missing."""
    rng = random.Random(1)
    for number in range(300, 330):
        steps = [(0, 64, 0, 0), (0, 2, rng.randrange(15000), 0)]
        request = f"RUN {number} 2500000 20000 " + ",".join(":".join(map(str, step)) for step in steps)
        observer.arm(number, {1: 1, MARKER: 0})
        reply = target.request(request, rf"R {number} 2 .*", timeout=3.0)[0]
        capture = observer.read(number, [1, MARKER])
        calls, _ = parse(steps, reply)
        sent = [value_of(c.i, place) for c in calls if c.rc == 0 for place in range(c.size)]
        assert capture["channels"][0][0] == 0 and capture["channels"][MARKER - 1][0] == 0
        assert len(edges(capture["channels"][MARKER - 1])[1]) == 4
        assert len(edges(capture["channels"][0])[1]) == changes(sent)
