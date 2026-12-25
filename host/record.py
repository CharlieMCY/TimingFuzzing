"""A round on the two boards, and its record (docs/record.md).

A test case is the speed of the round and its calls, each with the fields that
the record keeps of it:

    {"speed": hz, "calls": [{"call": name, "size": n, "data": value or None,
                             "place": "main" | "masked" | "callback", "gap": cycles, "masked": cycles}, ...]}

The target makes the calls and sends what it saw (firmware/target/core/core.c),
the observer captures the marker and the lines of the driver, and host.wire
reads the capture as the data units on the line.
"""

from __future__ import annotations

import re
from dataclasses import dataclass

from host import wire
from host.protocol import Board, unseal
from host.serialport import Port, PortError

PLACES = ("main", "masked", "callback")
NUMBER = r"(-|-?\d+)"


@dataclass
class Reply:
    """What the target sent after a round."""

    calls: list[dict]
    """For each call: `entry` and `back`, the two readings of the cycle counter
    around the edge of the marker at its entry and at its return; `callback`;
    `value`, None if the call was not made."""
    notes: list[dict]
    lost: int


def request(number: int, case: dict, names: list[str], wait: int) -> str:
    """The request for a round. `names`: the calls of the driver in the order
    of its adapter; `wait`: cycles for which the round goes on after its last call."""
    steps = []
    for call in case["calls"]:
        masked = call["masked"] if call["place"] == "masked" else 0
        steps.append(f"{names.index(call['call'])}:{call['size']}:{call['data'] or 0}:{call['gap']}:{masked}:"
                     f"{int(call['place'] == 'callback')}")
    return f"RUN {number} {case['speed']} {wait} {','.join(steps)}"


def value_of(word: str) -> int | None:
    return None if word == "-" else int(word)


class Target:
    """The target board with the core of the target firmware."""

    def __init__(self, port: Port, build: str):
        self.port, self.board = port, Board(port)
        port.cancel_line()
        self.hz = int(self.board.request("PING", rf"T 2 {re.escape(build)} (\d+)", retries=20, timeout=0.5)[1])
        """Cycles of the target in a second."""

    def run(self, number: int, case: dict, names: list[str], wait: int) -> Reply | None:
        """Makes the calls of a round. None: the target did not answer in the
        time that the round can take."""
        calls = case["calls"]
        cycles = sum(call["gap"] for call in calls) + wait * (1 + sum(call["place"] == "callback" for call in calls))
        limit = self.board.timeout + cycles / self.hz
        try:
            reply = self.board.request(request(number, case, names, wait),
                                       rf"R {number} {len(calls)} (\d+) (\d+)((?: {NUMBER}){{{6 * len(calls)}}})", timeout=limit)
        except PortError:
            return None
        words = reply[3].split()
        seen = []
        for i in range(len(calls)):
            entry, entry_width, back, back_width, callback = (int(word) for word in words[6 * i:6 * i + 5])
            seen.append({"entry": (entry, entry + entry_width), "back": (back, back + back_width),
                         "callback": bool(callback), "value": value_of(words[6 * i + 5])})
        notes = []
        for _ in range(int(reply[1])):
            line = unseal(self.port.read_line(self.board.timeout))
            note = re.fullmatch(rf"N {number} (\d+) {NUMBER} {NUMBER} (.+)", line)
            if note is None:
                raise PortError(f"{self.port.path}: {line!r} is no notification of round {number}")
            notes.append({"name": note[4], "time": int(note[1]), "request": value_of(note[2]), "amount": value_of(note[3])})
        return Reply(seen, notes, int(reply[2]))


def readings(reply: Reply) -> list[tuple[int, int]]:
    """The two readings around each edge of the marker, in the order of time."""
    return sorted(pair for call in reply.calls for pair in (call["entry"], call["back"]))


def record(case: dict, reply: Reply | None, units: list[wire.Unit] | None, frame: float, unit: float) -> dict:
    """The record of a round. `units`: the data units on the line, None if the
    round has no capture that can be read; `frame`, `unit`: cycles that a
    request takes on the line besides its data units, and that one data unit takes."""
    asked = [{field: call[field] for field in ("call", "size", "data", "place", "gap", "masked")} for call in case["calls"]]
    made = None if reply is None else [
        {**call, "begin": sum(seen["entry"]) / 2, "end": sum(seen["back"]) / 2, "callback": seen["callback"],
         "return": seen["value"]} for call, seen in zip(asked, reply.calls)]
    return {"speed": case["speed"], "frame": frame, "unit": unit,
            "calls": made,
            "notifications": None if reply is None else reply.notes,
            "lost": None if reply is None else reply.lost,
            "wire": None if units is None else [
                {"begin": u.begin, "end": None if u.end == wire.INF else u.end, "margin": u.margin, "data": u.value}
                for u in units]}


def run(target: Target, observer: wire.Observer, number: int, case: dict, names: list[str], wait: int,
        signal: dict | None = None, clocks: tuple[float, float] = (0, 0)) -> dict:
    """Runs a test case on the two boards and returns its record. `signal`: how
    the output of the driver is read (host.wire.DECODERS), None for a round
    without such an output; `clocks`: clocks of the round's speed that a
    request takes besides its data units, and that one data unit takes."""
    bit = target.hz / case["speed"]
    lines = wire.lines_of(signal)
    observer.arm(number, lines)
    reply = target.run(number, case, names, wait)
    capture = observer.read(number, sorted(lines))
    units = None
    if reply is not None and signal is not None:
        try:
            units = wire.units(signal, capture, readings(reply), bit)
        except wire.Unusable:
            pass
    return record(case, reply, units, clocks[0] * bit, clocks[1] * bit)
