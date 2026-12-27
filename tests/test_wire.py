"""Tests of the physical side: the observer's replies, the common time of both
boards, and the decoding of the output into data units."""

import random

import pytest

from host.protocol import seal
from host.wire import (DAMAGED, DIGITS, MARKER, RATIO, Clock, Observer, Unit, Unusable, can, during, edges, lines_of,
                       halves, irda, numbers, spi, square, uart, units)

from fakes import fake_board

CPU, HZ = 80_000_000, 16_000_000
"""Cycles of the target and ticks of the observer in one second."""
UART = {"code": "uart", "frame": 10}


def text_of(ticks):
    """The edge times as the observer sends them."""
    text, last = "", 0
    for tick in ticks:
        assert tick >= last, "the edges are in the order of time"
        value, last = tick - last, tick
        while True:
            part, value = value & 31, value >> 5
            text += DIGITS[part | (32 if value else 0)]
            if not value:
                break
    return text


def test_numbers_and_edges():
    assert numbers(text_of([5, 37, 40000, 40001])) == [5, 32, 39963, 1]
    assert edges([0, 1, 1, text_of([5, 37])]) == (1, [5, 37])
    assert edges([0, 0, 0, "-"]) == (0, [])
    with pytest.raises(Unusable, match="more edges than the observer stores; DMA error"):
        edges([5, 1, 1, ""])
    with pytest.raises(Unusable, match="does not fit the levels"):
        edges([0, 1, 1, text_of([5])])


# ---- one time for both boards -----------------------------------------------

def marker_of(cycles, rate=5.02, start=777.3):
    return 0, [int(start + cycle / rate) for cycle in cycles]


def readings_of(cycles):
    """The two readings of the target around each edge, 4 cycles apart."""
    return [(cycle - 2, cycle + 2) for cycle in cycles]


def test_the_clock_follows_the_marker():
    cycles = [31, 585, 9616, 10030, 800000, 800400]
    clock = Clock(marker_of(cycles), readings_of(cycles))
    assert clock.rate == pytest.approx(5.02, rel=1e-4)
    for cycle in [31, 300, 5000, 10030, 123456, 800400, 900000, -4000]:    # also before and after the marker
        assert clock(777.3 + cycle / 5.02) == pytest.approx(cycle, abs=6)
    least = clock.rate + 2                                                 # one tick, and half the distance of the two readings
    assert clock.margin(31) == clock.margin(10030) == least                # least at a point
    assert clock.margin(300) == pytest.approx(least + RATIO * 269)         # and more with the distance to the nearer one
    assert clock.margin(400000) == pytest.approx(least + RATIO * 389970)
    beyond = RATIO + (clock.rate + 4) / (800400 - 31)                      # the two end points leave the rate open as well
    assert clock.margin(-4000) == pytest.approx(least + 4031 * beyond)
    assert clock.margin(900000) == pytest.approx(least + 99600 * beyond)


def test_the_bound_of_a_point_is_half_the_distance_of_its_two_readings():
    cycles = [31, 585, 9616, 10030]
    clock = Clock(marker_of(cycles), [(29, 33), (582, 588), (9614, 9618), (10028, 10032)])
    assert clock.cycles[1] == 585 and clock.bounds == [2, 3, 2, 2]
    assert clock.margin(585) == clock.rate + 3
    assert clock.margin(400) == pytest.approx(clock.rate + 3 + RATIO * 185)   # the larger bound of the two points around it


@pytest.mark.parametrize("change, reason", [
    (lambda ticks: ticks[:-1], "5 marker edges for 3 calls"),
    (lambda ticks: ticks + [ticks[-1] + 9], "7 marker edges for 3 calls"),
    (lambda ticks: ticks[:1] + [ticks[1] + 40] + ticks[2:], "do not fit"),  # an interrupt between marker and clock
    (lambda ticks: ticks[:4] + [ticks[4] - 400] + ticks[5:], "do not fit"),
    (lambda ticks: ticks[:4] + [tick + 32768 for tick in ticks[4:]], "do not fit"),    # half a period of the counter
])
def test_a_marker_that_does_not_fit_the_calls_is_not_used(change, reason):
    cycles = [31, 585, 9616, 10030, 800000, 800400]
    level, ticks = marker_of(cycles)
    with pytest.raises(Unusable, match=reason):
        Clock((level, change(ticks)), readings_of(cycles))
    with pytest.raises(Unusable):
        Clock((1, ticks), readings_of(cycles))                             # the marker rests at 0


# ---- the decoder ------------------------------------------------------------

def line_of(frames, bit, quantum=1.0):
    """Edge times of frames (start, value) on a line that rests at 1."""
    level, times = 1, []
    for start, value in frames:
        for place, wanted in enumerate([0, *((value >> n) & 1 for n in range(8)), 1]):
            if wanted != level:
                level = wanted
                times.append(quantum * round((start + place * bit) / quantum))
    return times


@pytest.mark.parametrize("speed", [9600, 115200, 921600])
def test_uart_frames_become_units(speed):
    bit, rng = CPU / speed, random.Random(speed)
    frames, start = [], 500.0
    for _ in range(300):
        frames.append((start, rng.randrange(256)))
        start += 10 * bit + rng.choice([0, 0, 0, 0.3 * bit, 7.7 * bit, 400 * bit])   # back to back, or after a pause
    found, slack = uart([(1, line_of(frames, bit, quantum=5.0))], bit, 10)
    assert slack == 5
    assert [unit.value for unit in found] == [value for _, value in frames]
    for unit, (start, _) in zip(found, frames):
        assert abs(unit.begin - start) <= 2.5 and unit.end == unit.begin + 10 * bit


def test_a_broken_frame_is_damaged():
    bit = 100.0
    times = line_of([(1000, 0x41), (5000, 0x42)], bit) + [7000.0, 8950.0] + line_of([(12000, 0x43)], bit)
    assert uart([(1, times)], bit, 10)[0] == [Unit(1000, 2000, 0x41), Unit(5000, 6000, 0x42), Unit(7000, 8000, DAMAGED),
                                              Unit(12000, 13000, 0x43)]
    assert uart([(1, [])], bit, 10)[0] == []
    assert uart([(0, [300.0, 900.0])], bit, 10)[0] == [Unit(900, 1900, DAMAGED)]  # the line falls and stays at 0
    # A frame that is cut in the first half of its start bit: the next edge begins a frame. Cut later, it takes the
    # first bits of the next frame for its own, as in a receiver.
    after = line_of([(5060, 0x41), (6060, 0x42)], bit)
    assert uart([(1, [5000.0, 5030.0] + after)], bit, 10)[0] == [Unit(5000, 5030, DAMAGED), Unit(5060, 6060, 0x41),
                                                                 Unit(6060, 7060, 0x42)]
    after = line_of([(5400, 0x41), (6400, 0x42)], bit)
    assert uart([(1, [5000.0, 5300.0] + after)], bit, 10)[0][0].value != 0x41


def levels_of(bits, bit, start, rest=1):
    """Edge times of a row of bits on a line that rests at `rest`."""
    level, times = rest, []
    for place, wanted in enumerate([*bits, rest]):
        if wanted != level:
            level = wanted
            times.append(start + place * bit)
    return times


def test_frames_with_parity_and_a_longer_stop():
    """A smartcard frame: 8 data bits, even parity, one and a half stop bits."""
    bit, times = 100.0, []
    for n, (value, parity) in enumerate([(0x41, 0), (0x43, 1), (0x43, 0)]):
        times += levels_of([0, *((value >> k) & 1 for k in range(8)), parity, 1], bit, 1000 + 1150 * n)
    found, slack = uart([(1, times)], bit, frame=11.5, bits=9, parity="even")
    assert found == [Unit(1000, 2150, 0x41), Unit(2150, 3300, 0x43), Unit(3300, 4450, DAMAGED)] and slack == 5.75


def pulses_of(frames, bit, lead):
    """Edge times of IrDA frames (start, value): a pulse of 3/16 bit for every 0, from `lead` of the bit on."""
    times = []
    for start, value in frames:
        for place, one in enumerate([0, *((value >> k) & 1 for k in range(8)), 1]):
            if not one:
                times += [start + (place + lead) * bit, start + (place + lead + 3 / 16) * bit]
    return times


@pytest.mark.parametrize("lead", [1 / 16, 7 / 16])
def test_irda_frames_become_units(lead):
    bit, rng = 694.0, random.Random(2)
    frames, start = [], 3000.0
    for _ in range(200):
        frames.append((start, rng.randrange(256)))
        start += 10 * bit + rng.choice([0, 0, 0.4 * bit, 30 * bit])
    frames += [(start, 0xFF), (start + 10 * bit, 0x00)]                      # only the start pulse; all pulses
    found, slack = irda([(0, pulses_of(frames, bit, lead))], bit, lead)
    assert [unit.value for unit in found] == [value for _, value in frames] and slack == 5
    assert all(abs(unit.begin - start) < 1e-6 and unit.end == unit.begin + 10 * bit
               for unit, (start, _) in zip(found, frames))
    stray = pulses_of([(1000.0, 0x5A)], bit, lead) + [1000 + (9 + lead) * bit, 1000 + (9 + lead + 3 / 16) * bit]   # in the stop bit
    assert irda([(0, stray)], bit, lead)[0] == [Unit(1000, 1000 + 10 * bit, DAMAGED)]
    assert irda([(0, [])], bit, lead)[0] == []


def clocked(units, bit, float_up=()):
    """Clock and data lines of bytes (start, value, pulses) sent highest bit first; the data changes half a
    clock before each rising edge. `float_up`: moments at which the idle clock floats up, and comes down again."""
    clock, data, level = [], [], 0
    for start, value, pulses in units:
        for n in range(pulses):
            wanted = (value >> (7 - n)) & 1
            if wanted != level:
                level = wanted
                data.append(start + n * bit - bit / 2)
            clock += [start + n * bit, start + (n + 0.5) * bit]
    for up, down in float_up:
        clock += [up, down]
    return [(0, sorted(clock)), (0, data)]


def test_spi_bytes_become_units():
    bit, rng = 256.0, random.Random(3)
    sent = [(10000 + 8 * bit * n, rng.randrange(256), 8) for n in range(64)]             # back to back
    sent += [(sent[-1][0] + 40 * bit, 0xA5, 8), (sent[-1][0] + 60 * bit, 0x00, 8)]
    lines = clocked(sent, bit, float_up=[(500, 9000), (sent[-1][0] + 20 * bit, sent[-1][0] + 5000 * bit)])
    found, slack = spi(lines, bit)
    assert [unit.value for unit in found] == [value for _, value, _ in sent] and slack == 0
    assert all((unit.begin, unit.end) == (start, start + 7.5 * bit) for unit, (start, _, _) in zip(found, sent))
    cut = clocked([(1000, 0xFF, 8), (1000 + 8 * bit, 0xFF, 3), (90000, 0x81, 8)], bit)   # a unit stopped after 3 bits
    assert [unit.value for unit in spi(cut, bit)[0]] == [0xFF, DAMAGED, 0x81]
    assert spi(clocked([(1000, 0x12, 5)], bit), bit)[0] == [Unit(1000, 1000 + 4.5 * bit, DAMAGED)]


def frame_of(identifier, data):
    """The bits of a CAN data frame on the line, stuffed, from the start bit to the end of frame; and for each
    data byte the place of its first bit on the line."""
    plain = [0, *((identifier >> k) & 1 for k in range(10, -1, -1)), 0, 0, 0, *((len(data) >> k) & 1 for k in (3, 2, 1, 0))]
    marks = []
    for value in data:
        marks.append(len(plain))
        plain += [(value >> k) & 1 for k in range(7, -1, -1)]
    check = 0
    for value in plain:
        check = (check << 1 & 0x7FFF) ^ (0x4599 if value ^ check >> 14 else 0)
    plain += [(check >> k) & 1 for k in range(14, -1, -1)]
    line, places, same, before = [], {}, 0, None
    for n, value in enumerate(plain):
        places[n] = len(line)
        line.append(value)
        same, before = (same + 1, before) if value == before else (1, value)
        if same == 5:
            line.append(1 - value)
            same, before = 1, 1 - value
    return line + [1] * 10, [places[mark] for mark in marks]


def test_can_frames_become_units():
    bit, rng = 80.0, random.Random(4)
    times, expected, start = [], [], 5000.0
    for _ in range(120):
        data = [rng.choice([0x00, 0xFF, rng.randrange(256)]) for _ in range(rng.randint(1, 8))]
        line, firsts = frame_of(rng.randrange(0x800), data)
        times += levels_of(line, bit, start)
        ends = firsts[1:] + [len(line)]
        expected += [(start + (first if n else 0) * bit, start + end * bit, value)
                     for n, (first, end, value) in enumerate(zip(firsts, ends, data))]
        start += (len(line) + rng.choice([3, 3, 3, 40, 900])) * bit           # three bits between two frames
    found, slack = can([(1, times)], bit)
    assert [(unit.begin, unit.end, unit.value) for unit in found] == expected and slack == 0
    line, _ = frame_of(0x123, [0x11, 0x22])
    broken = levels_of(line[:40] + [0] * 8, bit, 1000.0)                    # an error frame cuts it
    assert [unit.value for unit in can([(1, broken)], bit)[0]][:1] == [DAMAGED]
    flipped = list(line)
    flipped[25] ^= 1                                                        # one wrong bit: the check sum tells
    assert DAMAGED in [unit.value for unit in can([(1, levels_of(flipped, bit, 1000.0))], bit)[0]]
    assert can([(1, levels_of(line, 86.8, 1000.0))], 86.8)[1] == pytest.approx(len(line) * 0.2)


def test_what_a_unit_holds_does_not_depend_on_the_conversion():
    """A round with one short call has two points close to each other, and the rate between them is rough.
    The frame is read on the observer's own time; only its begin and its end take the rate of the points."""
    bit, per = CPU / 500000, CPU // HZ
    line, _ = frame_of(0xA5, [0xA5] * 8)
    frame = [int(time / per) for time in levels_of(line, bit, 5000.0)]
    for back in (87, 88, 89):                   # ticks from the entry of the call to its return: 440 cycles
        capture = {"hz": HZ, "channels": [None, [0, 0, 0, text_of([900, 900 + back])], None, [0, 1, 1, text_of(frame)]]}
        found = units({"code": "can", "lines": [4]}, capture, [(4498, 4502), (4938, 4942)], bit, CPU)
        assert [unit.value for unit in found] == [0xA5] * 8
        assert abs(found[0].begin - 5000) <= found[0].margin and abs(found[-1].end - (5000 + len(line) * bit)) <= found[-1].margin


def test_lines_that_show_only_that_the_device_works():
    bit = 80.0
    assert during([(0, [1000, 3210, 3260, 4000])], bit) == ([Unit(1000, 3210, None), Unit(3260, 4000, None)], 0)
    assert during([(1, [400, 500])], bit) == ([Unit(500, float("inf"), None)], 0)          # high at first; never done
    moves = [t for n in range(5) for t in (2000 + 400 * n, 2200 + 400 * n)] + [9000, 9160]
    changes = [1000, 1160, 1320, 1480, 5000, 5160, 9000]    # every 2 clocks while the device works
    assert square([(1, changes)], bit, half=2) == ([Unit(920, 1560, None), Unit(4920, 5240, None), Unit(8920, 9080, None)], 80)
    assert square([(0, changes)], bit, half=2) == square([(1, changes)], bit, half=2)      # whatever the level
    assert square([(1, [1000, 1239])], bit, half=2)[0] == [Unit(920, 1319, None)]          # nearer to 2 clocks than to 4
    assert square([(1, [1000, 1241])], bit, half=2)[0] == [Unit(920, 1080, None), Unit(1161, 1321, None)]
    assert square([(1, [])], bit, half=2) == ([], 80)
    found, slack = halves([(0, moves)], bit, unit=5)        # a unit is 5 clocks, 400 cycles
    assert [(unit.begin, unit.end) for unit in found] == [(2000, 2400), (2400, 2800), (2800, 3200), (3200, 3600),
                                                         (3600, 4000), (9000, 9360)]
    assert slack == pytest.approx(40)                       # the computed times: a tenth of the unit
    # A transfer stopped before the middle of its third unit leaves the line high. The next one begins at
    # 6000: its first unit shows only the falling edge in its middle.
    stopped = [2000, 2200, 2400, 2600, 2800, 6200, 6400, 6600]
    assert [(unit.begin, unit.end) for unit in halves([(0, stopped)], bit, unit=5)[0]] == [
        (2000, 2400), (2400, 2800), (6000, 6400), (6400, 6800)]
    assert halves([(1, [300, 500, 700])], bit, unit=5)[0] == [Unit(100, 500, None), Unit(500, 900, None)]     # high at first


# ---- the observer board -----------------------------------------------------

def observer_of(capture, lose=()):
    """Answers of an observer that holds `capture`; the requests in `lose` get no reply once."""
    lost = set(lose)

    def answer(request):
        fields = request.split()
        if request in lost:
            lost.discard(request)
            return b""
        if fields[0] == "PING":
            return (seal(f"O 2 f767 {HZ} 4") + "\n").encode()
        if fields[0] == "ARM":
            return (seal(f"A {fields[1]}") + "\n").encode()
        flags, start, stop, text = capture["channels"][int(fields[2]) - 1]
        values, first = numbers(text), int(fields[3])
        part = values[first:first + min(int(fields[4]), 3)]
        ticks = [sum(values[:first + n + 1]) for n in range(len(part))]
        data = text_of(ticks)[len(text_of(ticks[:0])):] if part else "-"
        if part and first:
            data = text_of([sum(values[:first]), *ticks])[len(text_of([sum(values[:first])])):]
        return (seal(f"D {fields[1]} {fields[2]} {flags} {start} {stop} {len(values)} {first} {len(part)} {data}") + "\n").encode()

    return answer


def test_the_observer_is_read_in_parts(board):
    board_fd, path = board
    capture = {"hz": HZ, "channels": [[0, 1, 1, text_of([10, 250, 251, 70000, 70010, 70500, 9999999, 10000000])],
                                      [0, 0, 0, text_of([8, 300])], None, None]}
    with fake_board(board_fd, observer_of(capture, lose={"GET 7 1 3 256", "GET 7 1 3 128"})) as seen:
        observer = Observer(path)
        observer.arm(7, {1: 1, 2: 0})
        assert (observer.hz, observer.count) == (HZ, 4) and observer.read(7, [1, 2]) == capture
        observer.close()
    assert seen.requests == ["PING", "ARM 7 1:1 2:0", "GET 7 1 0 256", "GET 7 1 3 256", "GET 7 1 3 128", "GET 7 1 3 64",
                             "GET 7 1 6 64", "GET 7 2 0 64"]          # fewer after a damaged reply


def test_the_observer_is_asked_for_more_again_after_many_good_replies(board):
    board_fd, path = board
    capture = {"hz": HZ, "channels": [None, [0, 0, 0, text_of([8, 300])], None, None]}
    with fake_board(board_fd, observer_of(capture, lose={"GET 1 2 0 256"})) as seen:
        observer = Observer(path)
        for _ in range(observer.AGAIN + 1):
            observer.read(1, [2])
        observer.close()
    assert seen.requests[1:] == ["GET 1 2 0 256"] + ["GET 1 2 0 128"] * observer.AGAIN + ["GET 1 2 0 256"]


def test_an_empty_capture(board):
    board_fd, path = board
    capture = {"hz": HZ, "channels": [None, [8, 0, 0, ""], None, [0, 1, 1, ""]]}
    with fake_board(board_fd, observer_of(capture)) as seen:
        observer = Observer(path)
        assert observer.read(3, [2, 4]) == capture
        observer.close()
    assert seen.requests == ["PING", "GET 3 2 0 256", "GET 3 4 0 256"]
    assert lines_of(None) == {2: 0} and lines_of({"code": "uart"}) == {1: 1, 2: 0} and MARKER == 2
    assert lines_of({"code": "can", "lines": [4]}) == {2: 0, 4: 1}
    assert lines_of({"code": "spi", "lines": [1, 3]}) == {1: 0, 2: 0, 3: 1} and lines_of({"code": "irda"}) == {1: 0, 2: 0}
    with pytest.raises(ValueError, match="rests low"):          # the observer board pulls channels 3 and 4 up
        lines_of({"code": "spi", "lines": [3, 1]})
