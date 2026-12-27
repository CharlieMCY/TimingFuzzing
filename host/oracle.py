"""The oracle: judges the record of a round with the contract of its driver
(docs/oracle.md, docs/record.md, docs/contract.md).

    python -m host.oracle <record.json> <contract.json>

It prints the broken promises of the round, one in a line, or `conforms`.
"""

from __future__ import annotations

import json
import sys
from copy import deepcopy
from dataclasses import dataclass, replace
from itertools import product

INF = float("inf")
REPORTS = ("return", "request", "stop")
"""How a stop can tell the end of the requests (`reports` of the contract)."""
ENDS = ("whole", "cut", "taken")
"""The meanings of a notification that end a request."""


@dataclass(frozen=True)
class Call:
    """One call of the record with its entry in the contract."""

    i: int
    """Its number in `calls` of the record."""
    rule: dict
    size: int
    data: int | None
    begin: float
    end: float
    value: int | None
    """`return` of the record."""

    @property
    def type(self) -> str:
        return self.rule["type"]

    @property
    def accepted(self) -> bool:
        return self.type != "query" and self.value is not None and self.value == self.rule["return"]["ok"]


@dataclass(frozen=True)
class End:
    """What tells the end of a request: a notification, or the return of a stop."""

    time: float
    meaning: str
    amount: int | None = None
    known: bool = True
    """False: the notification named no request, and it is not known which of
    several requests it ends. Such an end is counted, and nothing else uses it."""


@dataclass(frozen=True)
class Unit:
    """One data unit of the record."""

    begin: float
    end: float
    margin: float
    data: int | None


def calls_of(record: dict, contract: dict) -> list[Call]:
    rules = {rule["call"]: rule for rule in contract["calls"]}
    return [Call(i, rules[c["call"]], c["size"], c["data"], c["begin"], c["end"], c["return"])
            for i, c in enumerate(record["calls"])]


class Round:
    """The record of a round, read with the contract."""

    def __init__(self, record: dict, contract: dict, calls: list[Call]):
        self.contract, self.calls = contract, calls
        self.starts = [c for c in calls if c.type == "start"]
        self.requests = [c for c in self.starts if c.accepted]
        self.stops = [c for c in calls if c.type == "stop" and c.accepted]
        meaning = {name: field for field, names in contract["notifications"].items() for name in names or ()}

        self.ends: dict[int, list[End]] = {c.i: [] for c in self.starts}
        """What told the end of each request, in the order of time."""
        self.stray = False
        """A notification that ends a request came without one to end."""
        self.flushes: list[float] = []
        """When the driver told that the device has transferred everything."""
        events = [(n["time"], 1, n) for n in record["notifications"] if n["name"] in meaning]
        events += [(s.end, 0, s) for s in self.stops if s.rule.get("reports") == "return"]
        owed = [s for s in self.stops if s.rule.get("reports") == "stop"]
        """Accepted stops that tell their own end and have not done so yet."""
        self.mixed: dict[int, float] = {}
        """Requests of which a notification without a request has ended one, and
        it is not known which: each with the time of the first such notification."""
        mixed = self.mixed
        for time, _, event in sorted(events, key=lambda e: e[:2]):
            if isinstance(event, Call):                 # the return of a stop ends the requests that are open
                for r in self.requests:
                    if r.begin < event.begin and not self.ends[r.i]:
                        self.ends[r.i].append(End(time, "cut"))
                continue
            what = meaning[event["name"]]
            if what == "flushed":
                self.flushes.append(time)
                continue
            due = what == "cut" and next((s for s in owed if s.begin <= time), None)
            if due:
                owed.remove(due)
            request, known = event["request"], True
            if request is None:                         # it names no request: the one without an end
                open_ = [r.i for r in self.requests if r.begin <= time and not self.ends[r.i]]
                if len(open_) > 1:
                    for i in open_:
                        mixed.setdefault(i, time)
                request = open_[0] if open_ else None
                known = request not in mixed
            if request in self.ends:
                self.ends[request].append(End(time, what, event["amount"], known))
            elif not due:
                self.stray = True
        self.silent = bool(owed)
        """An accepted stop that tells its own end has not told it."""

        self.stopped: dict[int, Call] = {}
        """Request -> the first accepted stop that met it open."""
        for s in sorted(self.stops, key=lambda s: s.begin):
            for r in self.requests:
                if r.end <= s.begin and not any(e.known and e.time < s.begin for e in self.ends[r.i]):
                    self.stopped.setdefault(r.i, s)

        self.units: dict[int | None, list[Unit]] | None = None
        """The data units on the line for each request; under None those of no request. None: the record has no `wire`."""
        if record["wire"] is not None:
            self.units = {None: [], **{c.i: [] for c in self.starts}}
            for u in record["wire"]:
                unit = Unit(u["begin"], INF if u["end"] is None else u["end"], u["margin"], u["data"])
                self.units[self.request_of(unit)].append(unit)

    def request_of(self, unit: Unit) -> int | None:
        """The request whose data this unit is.

        Every start of a round hands another value to the driver. A unit with
        data belongs to the start, made before it, that handed over its value
        and still lacks units. A unit without data, on an output that carries
        none, belongs to the oldest request that still lacks a unit, and that no
        stop has ended before it.
        """
        have = {i: len(units) for i, units in self.units.items() if i is not None}
        made = [c for c in self.starts if c.begin - unit.margin <= unit.begin and have[c.i] < c.size]
        if unit.data is not None:
            mine = [c.i for c in made if c.data == unit.data]
        else:
            mine = [c.i for c in made if c.accepted and not
                    (c.i in self.stopped and self.stopped[c.i].end + unit.margin < unit.begin)]
        return mine[0] if mine else None

    def transfer(self, r: Call) -> tuple[float, float, float]:
        """Where the data of a request stands in time: before `lo` the device
        surely still works on it, after `hi` it surely does not, and before
        `whole` it surely has not moved all its data. Without data units the
        device works on a request until the driver tells its end."""
        if self.units is None:
            if self.ends[r.i] and not self.ends[r.i][0].known:
                return -INF, INF, -INF
            end = self.ends[r.i][0].time if self.ends[r.i] else INF
            return end, end, -INF
        mine = self.units[r.i]
        if not mine:
            return -INF, -INF, INF
        lo, hi = mine[-1].end - mine[-1].margin, mine[-1].end + mine[-1].margin
        return lo, hi, lo if len(mine) == r.size else INF

    def over(self, r: Call, t: float) -> bool:
        """For the driver the request has ended before `t`, whatever the device
        still does: a stop has met it, or the driver has told that it took all
        its data."""
        stop = self.stopped.get(r.i)
        return stop is not None and stop.begin < t or any(e.known and e.meaning == "taken" and e.time < t for e in self.ends[r.i])

    def in_work(self, c: Call) -> tuple[int, int]:
        """How many requests are in work during the call: during all of it at
        least, and at some moment of it at most."""
        before = [r for r in self.requests if r.end <= c.begin]
        least = sum(c.end < self.transfer(r)[0] and not self.over(r, c.end) for r in before)
        most = sum(not (any(e.known and e.time < c.begin for e in self.ends[r.i])
                        and (self.over(r, c.begin) or self.transfer(r)[1] < c.begin)) for r in before)
        return least, most


# ---- the three questions -----------------------------------------------------

def on_line(seen: Round) -> set[str]:
    """1. Is every data unit on the line the data of an accepted request, and is it all there?"""
    bad = set()
    if seen.units[None]:
        bad.add("line: data of no request")
    for c in seen.starts:
        mine, ends = seen.units[c.i], seen.ends[c.i]
        if not c.accepted:
            if mine:
                bad.add("line: data of a refused request")
            continue
        if len(mine) < c.size and c.i not in seen.stopped:
            bad.add("line: data missing")
        if ends and ends[0].known and ends[0].meaning != "taken" and any(ends[0].time < unit.begin - unit.margin for unit in mine):
            bad.add("line: data after the end of its request was told")
    return bad


def said(seen: Round) -> set[str]:
    """2. Is what the driver says true for the device at that time?

    A return value speaks of some moment of its call, and a notification of the
    moment at which it comes. It is false if it holds at no such moment.
    """
    bad, capacity = set(), seen.contract["capacity"]
    for c in seen.calls:
        if c.value is None:
            continue
        rule, (least, most) = c.rule["return"], seen.in_work(c)
        if c.type == "query":
            if rule["busy"] is not None and c.value == rule["busy"] and most < 1:
                bad.add("said: busy, but no request is in work")
            elif rule["idle"] is not None and c.value == rule["idle"] and least > 0:
                bad.add("said: idle, but a request is in work")
            continue
        if c.type == "start":
            if capacity is None:
                continue
            name, refusal = "start", rule["full"]
            low, high = (0, capacity - 1) if c.accepted else (capacity, INF)
        else:
            name, refusal = "stop", rule["idle"]
            low, high = (1, INF) if c.accepted else (0, 0)
        if refusal is None or refusal == rule["ok"]:
            continue
        if c.accepted:
            if high < least or most < low:
                bad.add(f"said: {name} accepted, had to be refused")
        elif high < least or most < low:
            bad.add(f"said: {name} refused, had to be accepted")
        elif c.value != refusal:
            bad.add(f"said: {name} refused with another code")

    for r in seen.requests:
        if not seen.ends[r.i] or not seen.ends[r.i][0].known:
            continue
        end, whole = seen.ends[r.i][0], seen.transfer(r)[2]
        if end.meaning == "whole" and end.time < whole:
            bad.add("said: complete, before all data was transferred")
        if end.meaning == "cut" and r.i not in seen.stopped:
            bad.add("said: ended early, but nothing stopped it")
        there = r.size if end.meaning == "whole" else len(seen.units[r.i]) if end.meaning == "cut" and seen.units is not None else None
        if end.amount is not None and there is not None and end.amount != there:
            bad.add("said: wrong amount")
    for t in seen.flushes:
        if any(t < seen.transfer(r)[2] for r in seen.requests
               if r.end <= t and not (r.i in seen.stopped and seen.stopped[r.i].begin < t)):
            bad.add("said: flushed, before all data was transferred")
    return bad


def told_once(seen: Round) -> set[str]:
    """3. Does the driver tell the end of every accepted request exactly once?"""
    bad = set()
    if seen.stray:
        bad.add("end: reported without an open request")
    if seen.silent:
        bad.add("end: stop accepted, never reported")
    for c in seen.starts:
        if not c.accepted:
            if seen.ends[c.i]:
                bad.add("end: reported for a refused request")
        elif not seen.ends[c.i]:
            bad.add("end: never reported")
        elif len(seen.ends[c.i]) > 1:
            bad.add("end: reported more than once")
    if seen.contract["notifications"]["flushed"]:
        last = -INF
        for t in seen.flushes:
            if not any(last < r.end <= t for r in seen.requests):
                bad.add("end: flushed reported with nothing sent")
            last = t
        if any(r.end > last and r.i not in seen.stopped for r in seen.requests):
            bad.add("end: flushed never reported")
    return bad


# ---- the verdict -------------------------------------------------------------

def readings(contract: dict) -> list[dict]:
    """The contract, or, where it leaves open how a stop tells the end, one
    contract for each way."""
    for i, call in enumerate(contract["calls"]):
        if call["type"] == "stop" and call.get("reports") is None:
            found = []
            for reports in REPORTS:
                reading = deepcopy(contract)
                reading["calls"][i]["reports"] = reports
                found += readings(reading)
            return found
    return [contract]


def orders(calls: list[Call]):
    """The orders in which the calls can have taken effect.

    A call takes effect at one moment between its entry and its return. A call
    in a callback can lie inside another one, and then either can have come
    first. An order is given as the calls with times that do not overlap: an
    outer call keeps one of the parts that the calls inside it leave of its time.
    """
    parts = []
    for o in calls:
        inner = sorted((c for c in calls if o.begin < c.begin and c.end < o.end), key=lambda c: c.begin)
        inner = [c for c in inner if not any(d.begin < c.begin and c.end < d.end for d in inner)]       # directly inside
        begins, ends = [o.begin, *(c.end for c in inner)], [*(c.begin for c in inner), o.end]
        parts.append([replace(o, begin=begin, end=end) for begin, end in zip(begins, ends)])
    for order in product(*parts):
        yield sorted(order, key=lambda c: c.begin)


def judge(record: dict, contract: dict, line: bool = True) -> list[str]:
    """The broken promises of a round; an empty list: it conforms. A round
    without a reply, or with more notifications than the record holds, has that
    as its one result. `line`: question 1 is asked; not for a `wire` that is
    computed and not observed (docs/method.md).

    There can be more than one course of events to try: for each way in which a
    stop can tell the end, where the contract leaves that open, and for each
    order in which the calls can have taken effect. One that conforms is enough.
    If none does, the result is that of the course with the fewest broken promises.
    """
    if record["calls"] is None:
        return ["no reply"]
    if record["lost"]:
        return ["notifications lost"]
    best = None
    for reading in readings(contract):
        for order in orders(calls_of(record, reading)):
            seen = Round(record, reading, order)
            bad = said(seen) | told_once(seen) | (on_line(seen) if line and seen.units is not None else set())
            if best is None or len(bad) < len(best):
                best = bad
            if not best:
                return []
    return sorted(best)


def main() -> None:
    record, contract = (json.load(open(path, encoding="utf-8")) for path in sys.argv[1:3])
    bad = judge(record, contract)
    print("\n".join(bad) or "conforms")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
