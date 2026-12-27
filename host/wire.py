"""The physical side of a round: what the observer board captured, and the data
units it shows.

The observer captures every edge of up to four lines with its own timer.
Channel 2 is the marker, whose level the target changes at the entry and at the
return of each call; it ties the observer's time to the target's, which notes
its cycle counter at the same edges. The other channels take the lines of the driver under test.

A decoder turns the edges of these lines into data units. configs/bench.json
names for each driver the form of its output, and the `signal` entry of the
form names the decoder and the channels that its lines are on, so another kind
of signal needs another decoder and nothing else.
"""

from __future__ import annotations

import re
from bisect import bisect_right
from dataclasses import dataclass, replace
from itertools import accumulate

from host.protocol import Board
from host.serialport import Port, PortError, PortStuck

MARKER = 2
"""Channel of the marker. Channels count from 1."""
INF = float("inf")
RATIO = 6.25e-4
"""The boards run from separate oscillators, and the rate of the two counters
against each other changes. Away from a point a converted time is off by up to
this part of its distance to the nearest point: the largest value of the
calibration (docs/alignment.md)."""
DIGITS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
FLAGS = ("more edges than the observer stores", "an edge was lost", "DMA error", "the capture ran too long")


DAMAGED = -1
"""The value of a unit whose signal breaks the form of a unit: a number that no data has."""


class Unusable(Exception):
    """The capture of a round cannot be read as hardware state."""


@dataclass(frozen=True)
class Unit:
    """One data unit on the line. Times are CPU cycles of the target."""

    begin: float
    end: float
    value: int | None
    """None: the output carries no data. DAMAGED: the signal breaks the form of a unit."""
    margin: float = 0.0
    """What `begin` and `end` can be off by."""


# ---- the observer board -----------------------------------------------------

def numbers(text: str) -> list[int]:
    """The numbers of a D line: 5 bits per character, the lowest first, and 32
    added to every character of a number but its last."""
    result, value, shift = [], 0, 0
    for character in "" if text == "-" else text:
        digit = DIGITS.index(character)
        value |= (digit & 31) << shift
        shift += 5
        if digit < 32:
            result.append(value)
            value = shift = 0
    if shift:
        raise ValueError("the last number is not complete")
    return result


class Observer:
    """The observer board on its serial port.

    Its serial converter loses bytes of a long reply when the host is busy, for
    example with a build; replies of 64 edges, about 150 bytes, then still arrive
    whole. Every request can be sent again: after a damaged reply
    the host asks for half as many edges, but for fewer than 64 only if the same
    request fails again and again, and for twice as many after AGAIN good ones."""

    TRIES, WAIT, EDGES, AGAIN = 60, 0.1, 256, 200


    def __init__(self, path: str):
        self.port = Port(path, quiet=0.03)
        self.board = Board(self.port, self.WAIT)
        self.port.cancel_line()
        reply = self.board.request("PING", r"O 2 \w+ (\d+) (\d+)", retries=self.TRIES)
        self.hz, self.count, self.size, self.good = int(reply[1]), int(reply[2]), self.EDGES, 0

    def close(self) -> None:
        self.port.close()

    def arm(self, round_id: int, lines: dict[int, int]) -> None:
        """Start a capture of the channels in `lines`; the one before is dropped.
        `lines`: channel -> the level at which its line rests."""
        self.board.request(f"ARM {round_id} " + " ".join(f"{channel}:{level}" for channel, level in lines.items()),
                           rf"A {round_id}", retries=self.TRIES)

    def read(self, round_id: int, wanted) -> dict:
        """Stop the capture and return it as it goes into the log: the timer
        rate, and for each channel in `wanted` its flags, its level at the start
        and at the stop, and the text of its edge times. The other channels
        stay None."""
        channels: list = [None] * self.count
        for channel in wanted:
            first, text, tries = 0, "", 0
            while True:
                try:
                    reply = self.board.request(f"GET {round_id} {channel} {first} {self.size}",
                                               rf"D {round_id} {channel} (\d+) ([01]) ([01]) (\d+) {first} (\d+) (\S+)")
                except PortStuck:
                    raise
                except PortError:
                    tries += 1
                    if tries > self.TRIES:
                        raise
                    self.size, self.good = max(self.size // 2, min(self.size, 64) if tries < 4 else 8), 0
                    continue
                self.size, self.good, tries = max(self.size, 64), self.good + 1, 0
                if self.good == self.AGAIN:
                    self.size, self.good = min(2 * self.size, self.EDGES), 0
                flags, start, stop, total, count = (int(reply[i]) for i in range(1, 6))
                text += "" if reply[6] == "-" else reply[6]
                first += count
                if first >= total or count == 0:
                    break
            channels[channel - 1] = [flags, start, stop, text]
        return {"hz": self.hz, "channels": channels}


def lines_of(signal: dict | None) -> dict[int, int]:
    """The channels that a round captures, each with the level at which its
    line rests: the marker and the lines of the signal."""
    lines = {} if signal is None else dict(zip(signal.get("lines", (1,)), REST[signal["code"]]))
    if any(level == 0 for channel, level in lines.items() if channel in HIGH):
        raise ValueError(f"a line that rests low cannot be on channel {' or '.join(map(str, HIGH))}")
    return dict(sorted({MARKER: 0, **lines}.items()))


def edges(channel: list | None) -> tuple[int, list[int]]:
    """(level at the start, tick of each edge) of one channel of a capture."""
    if channel is None:
        raise Unusable("a channel of the signal was not read")
    flags, start, stop, text = channel
    if flags:
        raise Unusable("; ".join(name for bit, name in enumerate(FLAGS) if flags >> bit & 1))
    ticks = list(accumulate(numbers(text)))
    if (start ^ len(ticks) & 1) != stop:
        raise Unusable("the number of edges does not fit the levels")
    return start, ticks


# ---- one time for both boards -----------------------------------------------

class Clock:
    """Turns ticks of the observer into CPU cycles of the target (docs/alignment.md).

    Every edge of the marker is a point that both boards know: the observer
    stores its tick, and the target reads its cycle counter just before and just
    after it, so the edge lies between the two readings. Between two points a
    time is interpolated; before the first and after the last one it follows the
    rate of the whole round.

    `readings`: the two readings of the target for each edge of the marker, in
    the order of time.
    """

    def __init__(self, marker: tuple[int, list[int]], readings: list[tuple[int, int]]):
        level, self.ticks = marker
        self.cycles = [(first + second) / 2 for first, second in readings]
        self.bounds = [(second - first) / 2 for first, second in readings]
        """How far the edge can lie from the middle of its two readings."""
        if level != 0 or len(self.ticks) != len(readings) or len(readings) < 2:
            raise Unusable(f"{len(self.ticks)} marker edges for {len(readings) // 2} calls")
        length = self.cycles[-1] - self.cycles[0]
        self.rate = length / (self.ticks[-1] - self.ticks[0])
        """CPU cycles in one tick. The observer stores whole ticks, so a time
        that rests on two of its values is off by less than one tick."""
        self.open = (self.rate + self.bounds[0] + self.bounds[-1]) / length
        """What the first and the last point leave open in the rate, as a part of it."""
        for k in range(1, len(readings) - 1):           # each point lies where its two neighbours put it
            before, after = self.cycles[k] - self.cycles[k - 1], self.cycles[k + 1] - self.cycles[k]
            if self.ticks[k + 1] == self.ticks[k - 1]:
                continue
            part = (self.ticks[k] - self.ticks[k - 1]) / (self.ticks[k + 1] - self.ticks[k - 1])
            allowed = (self.rate + self.bounds[k] + (1 - part) * self.bounds[k - 1] + part * self.bounds[k + 1]
                       + RATIO * min(before, after))
            if abs(before - part * (before + after)) > allowed:
                raise Unusable("the marker and the times of the calls do not fit")

    def margin(self, cycle: float) -> float:
        """What a time from the observer can be off by, in cycles."""
        if cycle < self.cycles[0] or cycle > self.cycles[-1]:
            end = 0 if cycle < self.cycles[0] else -1
            return self.rate + self.bounds[end] + abs(cycle - self.cycles[end]) * (RATIO + self.open)
        k = min(max(bisect_right(self.cycles, cycle), 1), len(self.cycles) - 1)
        return (self.rate + max(self.bounds[k - 1], self.bounds[k])
                + RATIO * min(cycle - self.cycles[k - 1], self.cycles[k] - cycle))

    def __call__(self, tick: float) -> float:
        k = min(max(bisect_right(self.ticks, tick), 1), len(self.ticks) - 1)
        if self.ticks[0] <= tick <= self.ticks[-1] and self.ticks[k] > self.ticks[k - 1]:
            part = (tick - self.ticks[k - 1]) / (self.ticks[k] - self.ticks[k - 1])
            return self.cycles[k - 1] + part * (self.cycles[k] - self.cycles[k - 1])
        k = 0 if tick < self.ticks[0] else -1
        return self.cycles[k] + (tick - self.ticks[k]) * self.rate


# ---- decoders: from edges to data units -------------------------------------

def reader(line: tuple[int, list[float]]):
    """A function that gives the level of a line at a moment."""
    level, times = line
    return lambda moment: level ^ bisect_right(times, moment) & 1


def rising(line: tuple[int, list[float]]) -> list[int]:
    """The numbers of the edges of a line that rise."""
    level, times = line
    return [k for k in range(len(times)) if (level ^ k & 1) == 0]


def uart(lines: list, bit: float, frame: float = 10, bits: int = 8, parity: str | None = None) -> tuple[list[Unit], float]:
    """Asynchronous frames on one line: the line rests at 1, a start bit at 0,
    `bits` bits with the lowest first, and the line back at 1 before the frame
    of `frame` bits ends. The value of a unit is its lowest 8 bits. With
    `parity` "even" the bits hold an even number of ones. `bit`: cycles of one bit.

    A frame begins at its first edge; its end follows from the bit time. The
    peripheral makes a bit from a whole number of clock cycles, so the nominal
    bit time is off by at most half a cycle, and the end by `frame` times that.
    A receiver checks the start bit in its middle: a line that is back at 1 by
    then has shown a broken unit, and the next edge can begin a frame.
    """
    (level, times), = lines
    at = reader(lines[0])
    units, k = [], 0
    while k < len(times):
        if (level ^ k & 1) == 0:                # this edge rises: no start bit
            k += 1
            continue
        start, last = times[k], times[k] + (frame - 0.5) * bit
        if at(start + bit / 2):
            units.append(Unit(start, times[k + 1], DAMAGED))
            k += 2
            continue
        value = sum(at(start + (1.5 + n) * bit) << n for n in range(bits))
        good = at(last) and (parity != "even" or bin(value).count("1") % 2 == 0)
        units.append(Unit(start, start + frame * bit, value & 0xFF if good else DAMAGED))
        k = bisect_right(times, last)
    return units, frame / 2


def irda(lines: list, bit: float, lead: float, frame: float = 10) -> tuple[list[Unit], float]:
    """IrDA frames on one line, which rests at 0. A frame is a start bit (0), 8
    data bits with the lowest first, and a stop bit (1). A bit that is 0 shows
    as a pulse of 3/16 of the bit time, which begins `lead` bit times into the
    bit; a bit that is 1 shows nothing."""
    times = [lines[0][1][k] for k in rising(lines[0])]
    units, k = [], 0
    while k < len(times):
        begin, value, good = times[k] - lead * bit, 0xFF, True
        k += 1
        while k < len(times) and times[k] < begin + (frame - 0.5) * bit:
            n = int((times[k] - begin) / bit)   # the bit that this pulse lies in
            value &= ~(1 << (n - 1)) & 0xFF
            good = good and 1 <= n <= 8
            k += 1
        units.append(Unit(begin, begin + frame * bit, value if good else DAMAGED))
    return units, frame / 2


def spi(lines: list, bit: float, bits: int = 8) -> tuple[list[Unit], float]:
    """Clocked data on two lines: the clock, which rests at 0 and gives one
    pulse for each bit, and the data, taken at the rising edge of each pulse,
    highest bit first. A data unit is `bits` pulses in a row; it begins with
    its first rising edge and ends with its last falling edge, which are both
    measured. `bit`: cycles of one clock.

    A pulse is half a clock long. When the device is off, the clock line can
    float up and stay there: that is no pulse.
    """
    (_, times), data = lines[0], reader(lines[1])
    pulses = [(times[k], times[k + 1]) for k in rising(lines[0])
              if k + 1 < len(times) and times[k + 1] - times[k] < 0.75 * bit]
    units, run = [], []
    for pulse in pulses:
        if run and pulse[0] - run[-1][0] > 1.5 * bit:       # a gap inside a unit
            units.append(Unit(run[0][0], run[-1][1], DAMAGED))
            run = []
        run.append(pulse)
        if len(run) == bits:
            value = 0
            for rise, _ in run:
                value = value << 1 | data(rise)
            units.append(Unit(run[0][0], run[-1][1], value))
            run = []
    if run:
        units.append(Unit(run[0][0], run[-1][1], DAMAGED))
    return units, 0


def can(lines: list, bit: float) -> tuple[list[Unit], float]:
    """Frames of a CAN controller on its transmit line, which rests at 1. A
    frame begins with a falling edge. Up to the end of its check sum, the bit
    after five equal bits in a row is a stuffed one and is left out. A data
    unit is one data byte. The first unit begins with the frame and the last
    one ends with it, after the seven bits of the end of frame, so the units of
    a frame cover all of it. `bit`: cycles of one bit."""
    (level, times), at = lines[0], reader(lines[0])
    off = abs(bit - round(bit))                 # a bit is a whole number of cycles
    units, slack, k = [], 0.0, 0
    while k < len(times):
        if (level ^ k & 1) == 0:                # a rising edge: no start of frame
            k += 1
            continue
        start, place, same, before, good, check = times[k], 0, 0, None, True, 0

        def read(summed: bool = True) -> int:
            """The next bit of the frame; a stuffed bit after it is skipped."""
            nonlocal place, same, before, good, check
            value = at(start + (place + 0.5) * bit)
            same, before = (same + 1, before) if value == before else (1, value)
            place += 1
            if same == 5:
                stuffed = at(start + (place + 0.5) * bit)
                good = good and stuffed != value            # six equal bits are an error on the bus
                same, before = 1, stuffed
                place += 1
            if summed:                                      # the check sum of CAN, polynomial 0x4599
                check = (check << 1 & 0x7FFF) ^ (0x4599 if value ^ check >> 14 else 0)
            return value

        head = [read() for _ in range(19)]      # start, 11 identifier, remote, extended, reserved, 4 length
        count = int("".join(map(str, head[15:])), 2)
        found = []
        if head[0] == 0 and head[13] == 0 and count <= 8:
            for _ in range(count):
                first, value = place, 0
                for _ in range(8):
                    value = value << 1 | read()
                found.append((first, value))
            sent = int("".join(str(read(summed=False)) for _ in range(15)), 2)
            tail = [at(start + (place + n + 0.5) * bit) for n in range(10)]    # delimiter, answer, delimiter, 7 end
            if found and good and sent == check and tail[0] and all(tail[2:]):
                ends = [first for first, _ in found[1:]] + [place + 10]
                units += [Unit(start + (first if n else 0) * bit, start + end * bit, value)
                          for n, ((first, value), end) in enumerate(zip(found, ends))]
                place, found = place + 10, None
        if found is not None:                   # not the form of a frame
            units.append(Unit(start, start + place * bit, DAMAGED))
        slack = max(slack, place * off)
        k = bisect_right(times, start + (place - 0.5) * bit)
    return units, slack


def during(lines: list, bit: float) -> tuple[list[Unit], float]:
    """A line that is high while the device has a request to work on, such as
    a timer output between the setting of an alarm and its time. Each time in
    which the line is high gives one unit, however many data units the request
    has; it ends with the falling edge, where the device is done."""
    (_, times) = lines[0]
    return [Unit(times[k], times[k + 1] if k + 1 < len(times) else INF, None) for k in rising(lines[0])], 0


def square(lines: list, bit: float, half: float) -> tuple[list[Unit], float]:
    """A line that changes its level every `half` clocks while the device has a
    request to work on, and stands still otherwise, such as the output of a
    timer that counts only while the timer of the driver is enabled. A row of
    changes is one unit. Two changes are of one row if the time between them is
    nearer to `half` clocks than to twice that.

    The device begins to work within `half` clocks before the first change of a
    row and stops within `half` clocks after its last one: the unit begins and
    ends in the middle of these times, and they can be off by half of them."""
    (_, times), step = lines[0], half * bit
    firsts = [k for k in range(len(times)) if k == 0 or times[k] - times[k - 1] > 1.5 * step]
    lasts = [k - 1 for k in firsts[1:]] + [len(times) - 1]
    return [Unit(times[a] - step / 2, times[b] + step / 2, None) for a, b in zip(firsts, lasts)], step / 2


def halves(lines: list, bit: float, unit: float) -> tuple[list[Unit], float]:
    """A line that is set at the begin of each data unit and cleared in its
    middle, such as a pin that a memory transfer writes. `unit`: clocks of one
    data unit. Each falling edge is the middle of a unit, which begins half a
    unit before it and ends half a unit after it. The rising edge of a unit
    tells its begin more exactly; a unit that follows a stopped one has none,
    because the line was left high. A unit that is stopped before its middle
    shows no falling edge and does not count. The computed times can be off
    by a tenth of a unit."""
    (level, times), half, units = lines[0], unit * bit / 2, []
    for k, fall in enumerate(times):
        if level ^ k & 1:                       # the line is high before this edge
            risen = k > 0 and abs(fall - times[k - 1] - half) <= half / 4
            units.append(Unit(times[k - 1] if risen else fall - half, fall + half, None))
    return units, half / 5


DECODERS = {"uart": uart, "irda": irda, "spi": spi, "can": can, "during": during, "square": square, "halves": halves}
"""Decoder for each `code` of a `signal` entry. `lines` of the entry names the
channels of its lines, channel 1 if left out; the other values are options of
the decoder. A decoder gets each line as (level before the first edge, times of
the edges) and the length of one clock of the round's speed, both in cycles. It returns the data
units and by how many cycles a time that it computes can be off."""
REST = {"uart": (1,), "irda": (0,), "spi": (0, 1), "can": (1,), "during": (0,), "square": (1,), "halves": (0,)}
"""The level at which each line of a signal rests, in the order of `lines`. The
observer holds a captured line at this level while nothing drives it. A data
line of `spi` has no level of its own then; it is taken to rest high."""
HIGH = (3, 4)
"""Channels whose inputs the observer board itself pulls up: a line on them
has to rest high."""


def units(signal: dict, capture: dict | None, readings: list[tuple[int, int]], bit: float, hz: int) -> list[Unit]:
    """The data units on the output in one round, each with its margin.

    The lines are decoded on the observer's own time, and only the begin and
    the end of each unit are then converted to the time of the target: what a
    unit holds does not depend on the conversion. For the decoder a tick counts
    as the cycles that it has by the rates of the two clocks.

    `readings`: the two readings of the target's cycle counter around each edge
    of the marker, in the order of time. `bit`: cycles of one clock of the
    round's speed. `hz`: cycles of the target in a second.
    """
    if capture is None:
        raise Unusable("no capture")
    clock, scale = Clock(edges(capture["channels"][MARKER - 1]), readings), hz / capture["hz"]
    lines = []
    for channel in signal.get("lines", (1,)):
        level, ticks = edges(capture["channels"][channel - 1])
        lines.append((level, [tick * scale for tick in ticks]))
    options = {key: value for key, value in signal.items() if key not in ("code", "lines")}
    found, slack = DECODERS[signal["code"]](lines, bit, **options)
    measured = {time for _, times in lines for time in times}           # an end that is an edge has its own margin
    converted = []
    for unit in found:
        begin, end = clock(unit.begin / scale), unit.end if unit.end == INF else clock(unit.end / scale)
        margin = max(clock.margin(begin), clock.margin(end) if unit.end in measured else 0) + slack
        converted.append(Unit(begin, end, unit.value, margin))
    return converted


def problem(text: str) -> str:
    """Short form of a reason, for counting."""
    return re.sub(r"\d+", "n", text)
