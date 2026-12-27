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

from host import openocd, wire
from host.protocol import Board, BoardError, unseal
from host.serialport import Port, PortError, PortStuck

PLACES = ("main", "masked", "callback")
NUMBER = r"(-|-?\d+)"
AGAIN, GONE = "again", "gone"
"""What a request can end with in the place of a reply."""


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
    """The request for a round, whose speed is set before it. `names`: the calls
    of the driver in the order of its adapter; `wait`: cycles for which the
    round goes on after its last call."""
    steps = []
    for call in case["calls"]:
        masked = call["masked"] if call["place"] == "masked" else 0
        steps.append(f"{names.index(call['call'])}:{call['size']}:{call['data'] or 0}:{call['gap']}:{masked}:"
                     f"{int(call['place'] == 'callback')}")
    return f"RUN {number} {wait} {','.join(steps)}"


def value_of(word: str) -> int | None:
    return None if word == "-" else int(word)


class Target:
    """The target board with the core of the target firmware."""

    TRIES = 5
    """How often a round is sent whose request or reply was damaged on its way."""

    def __init__(self, port: Port, build: str, probe: openocd.Probe | None = None):
        self.port, self.board, self.build, self.probe = port, Board(port), build, probe
        port.cancel_line()
        self.hz = int(self.ping(retries=20, timeout=0.5)[1])
        """Cycles of the target in a second."""

    def ping(self, **options) -> re.Match[str]:
        return self.board.request("PING", rf"T 2 {re.escape(self.build)} (\d+)", **options)

    def restart(self) -> None:
        """Starts the firmware again, so that the driver starts afresh."""
        if self.probe is not None:
            result = openocd.reset(self.probe)
            if not result.ok:
                raise SystemExit(result.output)
        self.port.cancel_line()
        self.ping(retries=20, timeout=0.5)

    def ask(self, text: str, pattern: str, timeout: float, more=lambda reply: None):
        """The reply to a request, with what `more` reads after it. AGAIN: the
        request has to be sent again, GONE: the firmware no longer answers.

        A request that arrives damaged is not carried out and is sent again.
        After a reply that does not arrive, the firmware is started again: if it
        still answered, the reply was lost on its way.
        """
        try:
            reply = self.board.request(text, pattern, timeout=timeout)
            return reply, more(reply)
        except PortStuck:
            raise
        except BoardError as error:
            if error.reason != "RX_ERROR":
                raise
            return AGAIN
        except PortError:
            try:
                self.ping(retries=2, timeout=0.3)
            except PortStuck:
                raise
            except (PortError, BoardError):
                self.restart()
                return GONE
            self.restart()
            return AGAIN

    def run(self, number: int, case: dict, names: list[str], wait: int, arm=lambda: None) -> Reply | None:
        """Sets the speed of a round and makes its calls. None: the firmware no
        longer answers. `arm` is called before each time the round is sent, after
        the speed is set: what the setting does to a line is no part of the round.
        """
        calls, speed = case["calls"], case["speed"]
        cycles = sum(call["gap"] for call in calls) + wait * (1 + sum(call["place"] == "callback" for call in calls))
        limit = self.board.timeout + cycles / self.hz
        for _ in range(self.TRIES):
            found = self.ask(f"SPEED {speed}", rf"S {speed}", self.board.timeout)
            if found in (AGAIN, GONE):
                if found is GONE:
                    return None
                continue
            arm()
            found = self.ask(request(number, case, names, wait),
                             rf"R {number} {len(calls)} (\d+) (\d+)((?: {NUMBER}){{{6 * len(calls)}}})", limit,
                             lambda reply: [self.note(number) for _ in range(int(reply[1]))])
            if found in (AGAIN, GONE):
                if found is GONE:
                    return None
                continue
            reply, notes = found
            words = reply[3].split()
            seen = []
            for i in range(len(calls)):
                entry, entry_width, back, back_width, callback = (int(word) for word in words[6 * i:6 * i + 5])
                seen.append({"entry": (entry, entry + entry_width), "back": (back, back + back_width),
                             "callback": bool(callback), "value": value_of(words[6 * i + 5])})
            return Reply(seen, notes, int(reply[2]))
        raise PortError(f"{self.port.path}: round {number} did not get through in {self.TRIES} tries")

    def note(self, number: int) -> dict:
        """The next line of the target: a notification of the round."""
        line = unseal(self.port.read_line(self.board.timeout))
        note = re.fullmatch(rf"N {number} (\d+) {NUMBER} {NUMBER} (.+)", line)
        if note is None:
            raise PortError(f"{self.port.path}: {line!r} is no notification of round {number}")
        return {"name": note[4], "time": int(note[1]), "request": value_of(note[2]), "amount": value_of(note[3])}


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


def run(target: Target, observer: wire.Observer | None, number: int, case: dict, names: list[str], wait: int,
        signal: dict | None = None, clocks: tuple[float, float] = (0, 0)) -> dict:
    """Runs a test case on the boards and returns its record. `observer`: None
    for a round that the observer board does not capture, whose record has no
    `wire`. `signal`: how the output of the driver is read
    (host.wire.DECODERS), None for a round without such an output; `clocks`:
    clocks of the round's speed that a request takes besides its data units,
    and that one data unit takes."""
    bit = target.hz / case["speed"]
    if observer is None:
        return record(case, target.run(number, case, names, wait), None, clocks[0] * bit, clocks[1] * bit)
    lines = wire.lines_of(signal)
    reply = target.run(number, case, names, wait, lambda: observer.arm(number, lines))
    capture = observer.read(number, sorted(lines))
    units = None
    if reply is not None and signal is not None:
        try:
            units = wire.units(signal, capture, readings(reply), bit, target.hz)
        except wire.Unusable:
            pass
    return record(case, reply, units, clocks[0] * bit, clocks[1] * bit)
