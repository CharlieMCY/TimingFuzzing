"""One logged round, as the campaign, the report, the audit and the sweep read it.

A round has a software side, the R line of the target, and a hardware side, the
capture of the observer. Three sources of evidence say where a request stands
inside the device:

    reports   the driver's own reports of an end
    model     the duration computed from the clock rate and the size
    wire      the data units that the observer saw on the output
"""

from __future__ import annotations

from host import wire
from host.contracts import BENCH
from host.method import (CALLBACK, IN_CALLBACK, MAIN, MASKED, Call, Contract, Note, Round, Sent, Transfer,
                         by_model, by_reports, by_wire, combinations, judge)
from host.wire import Unusable

CPU = 80_000_000
"""CPU clock of the target in Hz; all times of a round are its cycles."""
SOURCES = ("reports", "model", "wire")
LOST = "the target could not store all notifications"


def signal_of(driver: str) -> dict | None:
    """How to read the output of a driver on the line; None: no decoder yet."""
    return BENCH[driver].get("signal")


def parse(steps, reply: str) -> tuple[list[Call], list[Note]]:
    """Read the R line of a round. `steps`: the calls of its request."""
    fields, times = reply.split()[3:], []
    for i in range(len(steps)):
        times.append([int(value) for value in fields[4 * i:4 * i + 4]])
    calls = []
    for i, ((kind, size, _, masked), (t_in, t_out, rc, called_back)) in enumerate(zip(steps, times)):
        around = [(outer[0], k) for k, outer in enumerate(times) if outer[0] < t_in and t_out < outer[1]]
        place = CALLBACK if called_back else MASKED if masked not in (0, IN_CALLBACK) else MAIN
        calls.append(Call(i, kind, size, t_in, t_out, rc, place, steps[max(around)[1]][0] if around else None))
    fields = fields[4 * len(steps) + 1:]
    notes = []
    for i in range(int(fields[0])):
        kind, owner, amount, t = fields[1 + 4 * i:5 + 4 * i]
        notes.append(Note(kind, None if owner == "-1" else int(owner),
                          None if amount == "-1" else int(amount), int(t)))
    return calls, notes


def lost(record: dict) -> bool:
    """The target could not store all notifications of the round, so its software
    record is not complete and no evidence judges the round."""
    return bool(int(record["reply"].split()[3 + 4 * len(record["steps"])]))


FIRST, ADD = (0, 42, 44, 23, 235, 210, 117, 159, 189), (241, 143, 3, 139, 47, 117, 113, 209, 163)
"""The buffer of a call holds its first value, then values that each differ from
the one before by a number that only this call has. The numbers are chosen so
that no value comes twice in a buffer, and the first value of a call comes in the
buffer of another call after 133 places at the earliest."""


def value_of(call: int, place: int) -> int:
    """What the target puts at a place of the buffer of a call (firmware/target/core/bench.c)."""
    return (FIRST[call] + ADD[call] * place) & 0xFF


PLACE_OF = [{value_of(call, place): place for place in range(256)} for call in range(len(FIRST))]
"""For each call: value -> its place."""


def put(units: list[wire.Unit], facts: Round, form: str = "data", clock: float = 1.0) -> list[Sent]:
    """Put each data unit on the line to the request whose data it shows.

    A unit with data fits one place in the buffer of every call (value_of). Of
    the calls made before it, it belongs to the one that waits for just this
    place. If several do, the units next to it decide: first whether the next one
    goes on with the same call, then whether the one before it was of this call.
    If none does, the unit and one next to it tell the call by the difference of
    their values. A unit that was on the line while a stop was at work can be cut
    and then show any value: it belongs to a request only if that request waits
    for it.

    A unit of another `form` carries no data (wire.FORMS), so only its time
    tells whose it is: a request accepted before it.

    counted   The unit is one data unit. The requests get their units in the
              order in which they were accepted: a unit goes to the oldest
              request that still lacks one, and not to a request that a stop
              has ended before. Its place is its number among the units of its
              request.
    whole     The unit is all the time in which the device works on the last
              request accepted before it. It stands for each data unit that
              this time has room for: place p, when the unit ends no earlier
              than the shortest request of p + 1 data units would, counted from
              the entry of the call. `clock`: cycles of one clock.
    second    For a timer whose counter goes round and whose line is high while
              the counter is not 0. The driver sets the counter back once after
              it has started it; at the end of its time the counter goes back to
              0 by itself and counts on until the driver switches it off. Each
              time the line falls for one clock, so a request has up to three
              units: a short one before the counter is set back, the one of the
              time itself, and, if the time ran out, the one in which the counter
              counts on. Of the units after one accepted request and before the
              next, the second is taken as `whole`, or the only one; the others
              are left out.
    """
    if form == "second":
        of: dict[int | None, list[wire.Unit]] = {}
        for unit in units:
            before = [c.i for c in facts.taken if c.t_in - unit.margin <= unit.begin]
            of.setdefault(before[-1] if before else None, []).append(unit)
        units, form = [u for i, mine in of.items() for u in (mine if i is None else mine[1:2] or mine)], "whole"
    line: list[Sent] = []
    waits = dict.fromkeys((c.i for c in facts.starts), 0)
    """The place for which each request waits."""
    for n, unit in enumerate(units):
        mine = [c for c in (facts.starts if form == "data" else facts.taken) if c.t_in - unit.margin <= unit.begin]
        owner = shown = None
        if form == "whole" and mine:
            last = mine[-1]
            room = [p for p in range(last.size)
                    if last.t_in + clock * facts.contract.duration(p + 1) <= unit.end + unit.margin]
            line += [Sent(unit.begin, unit.end, unit.margin, last.i, p) for p in room or [None]]
            continue
        if form == "data" and unit.value is not None:
            fits = {c.i: PLACE_OF[c.i][unit.value] for c in mine if PLACE_OF[c.i][unit.value] < c.size}

            def next_to(i: int, step: int) -> bool:
                """The unit beside this one shows the place beside this one in the buffer of call i."""
                return 0 <= n + step < len(units) and units[n + step].value == value_of(i, fits[i] + step)

            waiting = [i for i in fits if waits[i] == fits[i]]
            if waiting:
                owner = max(waiting, key=lambda i: (next_to(i, 1), bool(line) and line[-1].owner == i, i))
            elif facts.cut_by(unit.begin - unit.margin, unit.end + unit.margin) is None:
                owner = max((i for i in fits if next_to(i, 1) or next_to(i, -1)), default=None)
            shown = fits.get(owner)
        elif form == "counted":
            mine = [c for c in mine if waits[c.i] < c.size and not
                    (c.i in facts.stopped and facts.stopped[c.i].t_out + unit.margin < unit.begin)]
            owner = mine[0].i if mine else None
            shown = waits.get(owner)
        if owner is not None:
            waits[owner] = shown + 1
        line.append(Sent(unit.begin, unit.end, unit.margin, owner, shown))
    return line


class Seen:
    """One round with a reply: both sides, and what each source of evidence says."""

    def __init__(self, contract: Contract, signal: dict | None, record: dict):
        self.contract = contract
        self.calls, self.notes = parse(record["steps"], record["reply"])
        self.clock = CPU / record["speed"]
        """Cycles of one clock of the round's speed."""
        self.facts = Round(contract, self.calls, self.notes)
        self.units: list[wire.Unit] = []
        self.line: list[Sent] | None = None
        """The units, each put to its request."""
        self.trouble: str | None = None
        """Why the round gives no evidence; None: it does."""
        try:
            if lost(record):
                raise Unusable(LOST)
            if signal is None:
                raise Unusable("no decoder for the output of this driver")
            moments = sorted(t for c in self.calls for t in (c.t_in, c.t_out))
            self.units = wire.units(signal, record.get("wire"), moments, self.clock)
            self.line = put(self.units, self.facts, wire.FORMS.get(signal["code"], "data"), self.clock)
        except Unusable as error:
            self.trouble = str(error)

    def evidence(self, source: str):
        """The evidence of a source, as method.judge takes it."""
        if source == "reports":
            return by_reports
        if source == "model":
            return lambda facts: by_model(facts, self.clock)
        if self.trouble is not None:
            raise Unusable(self.trouble)
        return lambda facts: by_wire(facts, self.line)

    def known(self, source: str) -> dict[int, Transfer]:
        return self.evidence(source)(self.facts)

    def judge(self, source: str) -> list[str]:
        """The broken promises by one source of evidence."""
        return judge(self.contract, self.calls, self.notes, self.evidence(source), self.line if source == "wire" else None)

    def combinations(self, source: str) -> set[tuple]:
        """The state combinations by one source of evidence."""
        return combinations(self.facts, self.known(source))


def verdict(contract: Contract, signal: dict | None, record: dict, source: str) -> list[str] | None:
    """The broken promises of a logged round by one source of evidence; an empty
    list: none. None: the source has no evidence for this round."""
    if record["reply"] is None:
        return ["no reply"]
    if lost(record):
        return None
    try:
        return Seen(contract, signal, record).judge(source)
    except Unusable:
        return None
