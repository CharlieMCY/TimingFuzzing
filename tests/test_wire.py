"""Tests of the physical side: the observer's replies, the common time of both
boards, and the decoding of the output into data units."""

import random

import pytest

from host.protocol import seal
from host.method import Round, Sent
from host.rounds import Seen, parse, put, signal_of, value_of
from host.contracts import CONTRACTS
from host.wire import (DRIFT, MARK, MARKER, TICKS, Clock, Observer, Unit, Unusable, can, during, edges, lines_of,
                       halves, irda, numbers, spi, uart)

from fakes import fake_board
from sim import CPU, HZ, Bench, text_of

UART = {"code": "uart", "frame": 10}


def test_numbers_and_edges():
    assert numbers(text_of([5, 37, 40000, 40001])) == [5, 32, 39963, 1]
    assert edges([0, 1, 1, text_of([5, 37])]) == (1, [5, 37])
    assert edges([0, 0, 0, "-"]) == (0, [])
    with pytest.raises(Unusable, match="more edges than the observer stores; DMA error"):
        edges([5, 1, 1, ""])
    with pytest.raises(Unusable, match="does not fit the levels"):
        edges([0, 1, 1, text_of([5])])


# ---- one time for both boards -----------------------------------------------

def marker_of(moments, rate=5.02, start=777.3):
    return 0, [int(start + cycle / rate) for cycle in moments]


def test_the_clock_follows_the_marker():
    moments = [31, 585, 9616, 10030, 800000, 800400]
    clock = Clock(marker_of(moments), moments)
    assert clock.rate == pytest.approx(5.02, rel=1e-4)
    for cycle in [31, 300, 5000, 10030, 123456, 800400, 900000, -4000]:    # also before and after the marker
        assert clock(777.3 + cycle / 5.02) == pytest.approx(cycle, abs=6)
    least = TICKS * clock.rate + MARK
    assert clock.margin(31) == clock.margin(10030) == least                # least at a marker edge
    assert clock.margin(300) == pytest.approx(least + DRIFT * 269)         # and more with the distance to the nearer one
    assert clock.margin(400000) == pytest.approx(least + DRIFT * 389970)
    assert clock.margin(-4000) == pytest.approx(least + DRIFT * 4031)
    assert clock.margin(900000) == pytest.approx(least + DRIFT * 99600)


@pytest.mark.parametrize("change, reason", [
    (lambda ticks: ticks[:-1], "5 marker edges for 3 calls"),
    (lambda ticks: ticks + [ticks[-1] + 9], "7 marker edges for 3 calls"),
    (lambda ticks: ticks[:1] + [ticks[1] + 40] + ticks[2:], "do not fit"),  # an interrupt between marker and clock
    (lambda ticks: ticks[:4] + [ticks[4] - 400] + ticks[5:], "do not fit"),
    (lambda ticks: ticks[:4] + [tick + 32768 for tick in ticks[4:]], "do not fit"),    # half a period of the counter
])
def test_a_marker_that_does_not_fit_the_calls_is_not_used(change, reason):
    moments = [31, 585, 9616, 10030, 800000, 800400]
    level, ticks = marker_of(moments)
    with pytest.raises(Unusable, match=reason):
        Clock((level, change(ticks)), moments)
    with pytest.raises(Unusable):
        Clock((1, ticks), moments)                                         # the marker rests at 0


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


def test_a_broken_frame_has_no_value():
    bit = 100.0
    times = line_of([(1000, 0x41), (5000, 0x42)], bit) + [7000.0, 8950.0] + line_of([(12000, 0x43)], bit)
    assert uart([(1, times)], bit, 10)[0] == [Unit(1000, 2000, 0x41), Unit(5000, 6000, 0x42), Unit(7000, 8000, None),
                                              Unit(12000, 13000, 0x43)]
    assert uart([(1, [])], bit, 10)[0] == []
    assert uart([(0, [300.0, 900.0])], bit, 10)[0] == [Unit(900, 1900, None)]  # the line falls and stays at 0
    # A frame that is cut in the first half of its start bit: the next edge begins a frame. Cut later, it takes the
    # first bits of the next frame for its own, as in a receiver.
    after = line_of([(5060, 0x41), (6060, 0x42)], bit)
    assert uart([(1, [5000.0, 5030.0] + after)], bit, 10)[0] == [Unit(5000, 5030, None), Unit(5060, 6060, 0x41),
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
    assert found == [Unit(1000, 2150, 0x41), Unit(2150, 3300, 0x43), Unit(3300, 4450, None)] and slack == 5.75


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
    assert irda([(0, stray)], bit, lead)[0] == [Unit(1000, 1000 + 10 * bit, None)]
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
    assert [unit.value for unit in spi(cut, bit)[0]] == [0xFF, None, 0x81]
    assert spi(clocked([(1000, 0x12, 5)], bit), bit)[0] == [Unit(1000, 1000 + 4.5 * bit, None)]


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
    assert [unit.value for unit in can([(1, broken)], bit)[0]][:1] == [None]
    flipped = list(line)
    flipped[25] ^= 1                                                        # one wrong bit: the check sum tells
    assert None in [unit.value for unit in can([(1, levels_of(flipped, bit, 1000.0))], bit)[0]]
    assert can([(1, levels_of(line, 86.8, 1000.0))], 86.8)[1] == pytest.approx(len(line) * 0.2)


def test_lines_that_show_only_that_the_device_works():
    bit = 80.0
    assert during([(0, [1000, 3210, 3260, 4000])], bit) == ([Unit(1000, 3210, 0), Unit(3260, 4000, 0)], 0)
    assert during([(1, [400, 500])], bit) == ([Unit(500, float("inf"), 0)], 0)          # high at first; never done
    moves = [t for n in range(5) for t in (2000 + 400 * n, 2200 + 400 * n)] + [9000, 9160]
    found, slack = halves([(0, moves)], bit, unit=5)        # a unit is 5 clocks, 400 cycles
    assert [(unit.begin, unit.end) for unit in found] == [(2000, 2400), (2400, 2800), (2800, 3200), (3200, 3600),
                                                         (3600, 4000), (9000, 9360)]
    assert slack == pytest.approx(40)                       # the computed times: a tenth of the unit
    # A transfer stopped before the middle of its third unit leaves the line high. The next one begins at
    # 6000: its first unit shows only the falling edge in its middle.
    stopped = [2000, 2200, 2400, 2600, 2800, 6200, 6400, 6600]
    assert [(unit.begin, unit.end) for unit in halves([(0, stopped)], bit, unit=5)[0]] == [
        (2000, 2400), (2400, 2800), (6000, 6400), (6400, 6800)]
    assert halves([(1, [300, 500, 700])], bit, unit=5)[0] == [Unit(100, 500, 0), Unit(500, 900, 0)]     # high at first


# ---- from a capture to the requests -----------------------------------------

def shown(line):
    """The requests and places of the data units, such as 0.2 for the third one of call 0."""
    return " ".join("-" if unit.owner is None else f"{unit.owner}.{'-' if unit.place is None else unit.place}" for unit in line)


def test_units_of_a_round_go_to_their_requests():
    bench = Bench()
    steps = [(0, 3, 0, 0), (1, 0, 300000, 0), (0, 2, 40000, 0), (0, 64, 900000, 0), (0, 2, 900000, 0)]
    reply, capture = bench.run(115200, 1000, steps)
    seen = Seen(CONTRACTS["zephyr-uart-tx"], signal_of("zephyr-uart-tx"), {"speed": 115200, "steps": steps,
                                                                           "reply": reply, "wire": capture})
    assert seen.trouble is None and len(seen.units) == 3 + 2 + 64 + 2
    assert shown(seen.line) == " ".join(["0.0 0.1 0.2 2.0 2.1", *(f"3.{n}" for n in range(64)), "4.0 4.1"])
    bit, calls = CPU / 115200, parse(steps, reply)[0]
    for unit in seen.line:                                  # every time is right within its margin
        begin = calls[unit.owner].t_in + 40 + 10 * unit.place * bit
        assert (unit.begin, unit.end) == pytest.approx((begin, begin + 10 * bit), abs=unit.margin)
    assert seen.line[0].margin < 21 < 200 < seen.line[5 + 32].margin < 300  # next to a call, and far from every call


def test_units_before_their_call_or_of_no_call_have_no_request():
    calls = parse([(0, 2, 0, 0), (0, 2, 0, 0)], "R 1 2 1000 1100 0 0 5000 5100 0 0 0 0")[0]
    first, second, other = value_of(0, 0), value_of(1, 0), value_of(0, 2)
    units = [Unit(500, 600, first), Unit(1200, 1300, first), Unit(1400, 1500, other), Unit(1600, 1700, 0x81),
             Unit(1800, 1900, None), Unit(4990, 5090, second), Unit(6000, 6100, second)]
    facts = Round(CONTRACTS["zephyr-uart-tx"], calls, [])
    line = put(units, facts)
    assert shown(line) == "- 0.0 - - - - 1.0" and line[1] == Sent(1200, 1300, 0.0, 0, 0)
    late = [Unit(4980, 5080, second, 15.0), Unit(4990, 5090, second, 15.0)]    # before the call, and not within the margin
    assert shown(put(late, facts)) == "- 1.0"


def test_every_value_tells_its_place_and_two_tell_their_call():
    """Nine buffers of 256 places, as in firmware/target/core/bench.c."""
    steps = {(value_of(call, 1) - value_of(call, 0)) % 256 for call in range(9)}
    assert len(steps) == 9
    for call in range(9):
        values = [value_of(call, place) for place in range(256)]
        assert len(set(values)) == 256
        assert all(values.index(value_of(other, 0)) >= 133 for other in range(9) if other != call)


def test_a_unit_goes_to_the_request_that_waits_for_it():
    """Call 1 stops call 0, of 200 units, after one unit. Then comes call 2."""
    steps = [(0, 200, 0, 0), (1, 0, 0, 0), (0, 3, 0, 0)]
    facts = Round(CONTRACTS["zephyr-uart-tx"], *parse(steps, "R 1 3 1000 1100 0 0 2000 2500 0 0 9000 9100 0 0 0 1 X 0 1 2200"))

    def line(*units):
        return shown(put([Unit(begin, begin + 500, value_of(*value)) for begin, value in units], facts))

    assert line((1100, (0, 0)), (9100, (2, 0)), (9600, (2, 1)), (10100, (2, 2))) == "0.0 2.0 2.1 2.2"
    assert line((1100, (0, 0)), (9100, (0, 1)), (9600, (2, 0)), (10100, (2, 1))) == "0.0 0.1 2.0 2.1"
    # The unit that is on the line while the stop is at work can be cut and then show any value.
    assert line((1100, (0, 0)), (1600, (0, 3)), (9100, (2, 0))) == "0.0 - 2.0"
    assert line((1100, (0, 0)), (1600, (0, 1)), (9100, (2, 0))) == "0.0 0.1 2.0"
    # Nobody waits for a unit: two in a row tell whose they are, a single one does not.
    assert line((1100, (0, 0)), (2600, (0, 7)), (3100, (0, 8)), (9100, (2, 0))) == "0.0 0.7 0.8 2.0"
    assert line((1100, (0, 0)), (2600, (0, 7)), (9100, (2, 0))) == "0.0 - 2.0"
    assert line((1100, (0, 0)), (9100, (2, 0)), (9600, (2, 0)), (10100, (2, 1))) == "0.0 2.0 2.0 2.1"      # repeated
    # The first value of call 2 is also that of place 133 or later of call 0, which waits for it: the next unit decides.
    place = next(p for p in range(256) if value_of(0, p) == value_of(2, 0))
    before = [Unit(1100 + n, 1101 + n, value_of(0, n)) for n in range(place)]
    assert shown(put([*before, Unit(9100, 9600, value_of(2, 0)), Unit(9600, 10100, value_of(2, 1))], facts)).endswith("2.0 2.1")


def test_units_without_data_go_to_the_requests_in_the_order_of_their_calls():
    calls = parse([(0, 2, 0, 0), (0, 2, 0, 0), (0, 3, 0, 0)], "R 1 3 1000 1100 0 0 2000 2100 -16 0 5000 5100 0 0 0 0")[0]
    facts = Round(CONTRACTS["zephyr-uart-tx"], calls, [])
    units = [Unit(900, 950, 0), Unit(1200, 1300, 0), Unit(2500, 2600, 0), Unit(4995, 5090, 0, 15.0), Unit(6000, 6100, 0)]
    assert shown(put(units, facts, "counted")) == "- 0.0 0.1 2.0 2.1"
    # The last unit of the first request moves after the second request was accepted: it is the first one's.
    late = [Unit(1200, 1300, 0), Unit(5050, 5150, 0), Unit(5200, 5300, 0), Unit(5400, 5500, 0), Unit(5600, 5700, 0),
            Unit(5800, 5900, 0)]
    assert shown(put(late, facts, "counted")) == "0.0 0.1 2.0 2.1 2.2 -"    # one unit more than the requests asked for
    # A stop ends the first request after one unit: what moves later is not its.
    calls = parse([(0, 2, 0, 0), (1, 0, 0, 0), (0, 3, 0, 0)], "R 1 3 1000 1100 0 0 2000 2100 0 0 5000 5100 0 0 0 0")[0]
    facts = Round(CONTRACTS["zephyr-uart-tx"], calls, [])
    assert shown(put(late, facts, "counted")) == "0.0 2.0 2.1 2.2 - -"


def test_a_unit_that_is_all_of_a_request_stands_for_the_data_units_it_has_room_for():
    """Requests of 3 data units of 10 clocks; a clock is 10 cycles, so the shortest request takes 300 cycles."""
    calls = parse([(0, 3, 0, 0), (0, 3, 0, 0), (0, 3, 0, 0)], "R 1 3 1000 1100 0 0 2000 2100 -16 0 5000 5100 0 0 0 0")[0]
    facts = Round(CONTRACTS["zephyr-uart-tx"], calls, [])
    units = [Unit(900, 950, 0), Unit(1040, 1310, 0, 12.0), Unit(5030, 5150, 0)]
    line = put(units, facts, "whole", 10.0)                 # done 310 cycles after the entry, and after 150: one unit
    assert shown(line) == "- 0.0 0.1 0.2 2.0" and line[1:4] == [Sent(1040, 1310, 12.0, 0, n) for n in range(3)]
    assert shown(put([Unit(1040, 1280, 0, 12.0)], facts, "whole", 10.0)) == "0.0 0.1"
    assert shown(put([Unit(5030, 5080, 0)], facts, "whole", 10.0)) == "2.-"                     # done before one unit
    assert shown(put([Unit(1040, float("inf"), 0, 12.0)], facts, "whole", 10.0)) == "0.0 0.1 0.2"   # never done: all of it


def test_of_the_highs_of_a_counter_that_goes_round_the_second_is_the_time_of_the_request():
    """As captured from the timer of NuttX on 2026-12-24, in CPU cycles: the counter is set back 11 us after its
    start, counts 200 us and then 24 us on; the second time was stopped after 146 us. A clock is 80 cycles."""
    out = [Unit(830, 1690, 0), Unit(1770, 17770, 0), Unit(17850, 19730, 0)]
    stopped = [Unit(87220, 88090, 0), Unit(88170, 99800, 0)]
    calls = parse([(0, 3, 0, 0), (0, 3, 0, 0)], "R 1 2 700 800 0 0 87100 87200 0 0 0 0")[0]
    facts = Round(CONTRACTS["zephyr-uart-tx"], calls, [])
    line = put(out + stopped, facts, "second", 80.0)
    assert [(s.begin, s.end, s.owner) for s in line if s.place == 0] == [(1770, 17770, 0), (88170, 99800, 1)]
    assert {(s.begin, s.end) for s in line} == {(1770, 17770), (88170, 99800)}
    alone = put([Unit(400, 500, 0), Unit(900, 5000, 0)], facts, "second", 80.0)     # one before every request, one high
    assert [(s.begin, s.owner) for s in alone if s.place in (None, 0)] == [(400, None), (900, 0)]


@pytest.mark.parametrize("spoil, reason", [
    (lambda capture: None, "no capture"),
    (lambda capture: {**capture, "channels": [[2, 1, 1, capture["channels"][0][3]], capture["channels"][1]]}, "an edge was lost"),
    (lambda capture: {**capture, "channels": [capture["channels"][0], [0, 0, 1, text_of(edges(capture["channels"][1])[1][:-1])]]},
     "3 marker edges for 2 calls"),
    (lambda capture: {**capture, "channels": [None, capture["channels"][1], None, None]}, "was not read"),
])
def test_a_round_without_a_usable_capture_gives_no_evidence(spoil, reason):
    steps = [(0, 3, 0, 0), (0, 2, 900000, 0)]
    reply, capture = Bench().run(115200, 1000, steps)
    contract = CONTRACTS["zephyr-uart-tx"]
    seen = Seen(contract, signal_of("zephyr-uart-tx"), {"speed": 115200, "steps": steps, "reply": reply,
                                                        "wire": spoil(capture)})
    assert reason in seen.trouble and seen.judge("reports") == [] and seen.judge("model") == []
    with pytest.raises(Unusable, match=reason):
        seen.judge("wire")
    assert Seen(contract, None, {"speed": 115200, "steps": steps, "reply": reply, "wire": capture}).trouble == \
        "no decoder for the output of this driver"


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
