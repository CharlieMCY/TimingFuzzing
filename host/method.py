"""The method (docs/method.md), in three parts that do not depend on each other:

    oracle      do the device and the driver tell one story that the documentation allows?
    coverage    where did a call meet an earlier request?
    mutation    when does the next call come?

It is the same for every driver. A driver enters only as data: its Contract
from host/contracts.py, the calls and notifications its adapter reports, and
the data units the observer saw on its output.

All three parts need to know where each request stands inside the device. That
knowledge is a parameter, the evidence, so that the same code runs with what
the software says, with what theory computes, and with what the observer
measured.
"""

from __future__ import annotations

from dataclasses import dataclass, replace
from itertools import groupby, product

INF = float("inf")
MAIN, MASKED, CALLBACK = PLACES = range(3)
"""Where a call is made: in the main program, there with interrupts masked, or
in a callback of the driver."""


# ---- contract: what the documentation of a driver promises ------------------

@dataclass(frozen=True)
class Start:
    """A call that opens a request."""

    ok: int = 0
    """Return value that accepts the request."""
    full: int | None = None
    """Return value when no more request fits. None: not documented."""
    most: int = 64
    """Largest size to test."""


@dataclass(frozen=True)
class Stop:
    """A call that ends the open requests early."""

    ok: int = 0
    """Return value that accepts the stop."""
    idle: int | None = None
    """Return value with nothing open. None: not documented."""
    reports: str | None = "request"
    """What says that it has ended the requests. `request`: one notification for
    each open request. `stop`: one notification for each accepted stop, also with
    nothing open. `return`: only the return of the call. None: not documented."""


@dataclass(frozen=True)
class Query:
    """A call that asks whether a request is open. It changes nothing."""

    busy: int | None = None
    """Return value that says: a request is open. None: not documented."""
    idle: int | None = None
    """Return value that says: no request is open. None: not documented."""

    @property
    def ok(self) -> int | None:
        return self.busy


REPORTS = ("return", "request", "stop")
NOT_MADE = -1000
"""REFUSED in firmware/target/core/adapter.h: the adapter has not made the call, because
the documentation forbids it at that moment or does not say what it does. The driver has
said nothing."""


@dataclass(frozen=True)
class Contract:
    """One driver interface."""

    calls: tuple[Start | Stop | Query, ...]
    """In the order of the adapter's list."""
    whole: str
    """Notifications that say: all data was transferred."""
    cut: str
    """Notifications that say: ended early."""
    capacity: int | None
    """Requests open at the same time. None: not documented."""
    clocks: tuple[float, float]
    """Shortest request in clocks of the speed: fixed part, part per data unit."""
    speeds: tuple[int, ...]
    """Clock rates to test, in Hz."""
    taken: str = ""
    """Notifications that say: the driver has taken all data of a request. The
    caller may go on; the data may still be on its way out of the device."""
    flushed: str = ""
    """Notifications that say: the device has transferred everything it was
    given. They end no request."""
    places: tuple[tuple[int, ...], ...] | None = None
    """For each call the places to test. None: all of them."""

    def duration(self, size: int) -> float:
        """Clocks that a request of `size` units takes at least."""
        return self.clocks[0] + self.clocks[1] * size


# ---- one round: what the software side shows --------------------------------

@dataclass(frozen=True)
class Call:
    """One call in a round. Times are CPU cycles."""

    i: int
    kind: int
    """Index in Contract.calls."""
    size: int
    t_in: int
    t_out: int
    rc: int
    place: int = MAIN
    inside: int | None = None
    """Kind of the call during which this one was made, in a callback."""


@dataclass(frozen=True)
class Note:
    """One notification of the driver."""

    kind: str
    owner: int | None
    """Call.i of the request it names. None: it names none."""
    amount: int | None
    """Units it reports. None: it reports none."""
    t: int


class Round:
    """The calls and notifications of one round, put in relation: which requests
    were accepted, which report ended each of them, and which a stop has met."""

    def __init__(self, contract: Contract, calls: list[Call], notes: list[Note]):
        self.contract, self.calls, self.notes = contract, calls, notes
        rule = self.rule = {c.i: contract.calls[c.kind] for c in calls}
        self.starts = [c for c in calls if isinstance(rule[c.i], Start)]
        self.taken = [c for c in self.starts if c.rc == rule[c.i].ok]
        self.stops = [c for c in calls if isinstance(rule[c.i], Stop) and c.rc == rule[c.i].ok]
        self.answered = [c for c in self.stops if rule[c.i].reports == "stop"]
        self.ends: dict[int, list[Note]] = {c.i: [] for c in self.starts}
        """The reports of an end, for each request."""
        self.stray = False
        """An end was reported without an open request."""
        self.flushes = sorted(n.t for n in notes if n.kind in contract.flushed)
        """When the driver told that the device has transferred everything."""
        cuts = 0
        reports = [(n.t, n) for n in notes if n.kind not in contract.flushed]
        reports += [(s.t_out, s) for s in self.stops if rule[s.i].reports == "return"]
        for t, report in sorted(reports, key=lambda r: r[0]):
            if isinstance(report, Call):
                for c in self.taken:
                    if c.t_in < report.t_in and not self.ends[c.i]:
                        self.ends[c.i].append(Note("stop", c.i, None, t))
                continue
            cuts += report.kind in contract.cut
            owner = report.owner
            if owner is None:
                owner = next((c.i for c in self.taken if c.t_in <= t and not self.ends[c.i]), None)
            if owner in self.ends:
                self.ends[owner].append(report)
            elif owner is not None or report.kind not in contract.cut or cuts > sum(s.t_in <= t for s in self.answered):
                self.stray = True
        self.stopped: dict[int, Call] = {}
        """Request -> the first accepted stop that met it open."""
        for s in sorted(self.stops, key=lambda s: s.t_in):
            for c in self.taken:
                if c.t_out <= s.t_in and not self.reported(c.i, s.t_in):
                    self.stopped.setdefault(c.i, s)

    def reported(self, i: int, t: float) -> bool:
        """The driver has reported the end of request `i` before `t`."""
        return any(n.t < t for n in self.ends[i])

    def first(self, i: int) -> Note | None:
        """The first report of the end of request `i`."""
        return self.ends[i][0] if self.ends[i] else None

    def cut_by(self, begin: float, end: float) -> Call | None:
        """The accepted stop that was at work during this time: from its call to
        its return, or to the report of the end of a request that it stopped."""
        for s in {stop.i: stop for stop in (*self.stops, *self.stopped.values())}.values():
            mine = [self.ends[i][0].t for i, stop in self.stopped.items() if stop is s and self.ends[i]]
            if s.t_in <= end and begin <= max([s.t_out, *mine]):
                return s
        return None


# ---- evidence: where a request stands inside the device ---------------------

@dataclass(frozen=True)
class Transfer:
    """What is known about one request inside the device. Times are CPU cycles."""

    begin: float
    """It starts to move data."""
    end: float
    """It has moved its last data unit."""
    lo: float
    """Before this the device surely still works on the request."""
    hi: float
    """After this it surely does not."""
    whole: float
    """Before this it surely has not moved all data of the request."""


def by_reports(facts: Round) -> dict[int, Transfer]:
    """What the software alone knows: a request occupies the device until the
    driver reports its end."""
    known = {}
    for c in facts.taken:
        end = facts.ends[c.i][0].t if facts.ends[c.i] else INF
        known[c.i] = Transfer(-INF, end, end, end, -INF)
    return known


def by_model(facts: Round, clock: float) -> dict[int, Transfer]:
    """What theory computes: a request begins with its call and takes the time
    of its data at the clock rate. After an accepted stop it completes the data
    unit that it has begun and moves no more. `clock`: cycles of one clock.

    The device makes a clock from a whole number of cycles, so a computed time
    is off by up to half a cycle for each clock. When during the call the data
    begins, theory does not say.
    """
    known = {}
    for c in facts.taken:
        at = [c.t_in + clock * facts.contract.duration(n) for n in range(c.size + 1)]  # unit n: from at[n] to at[n + 1]
        stop = facts.stopped[c.i].t_in if c.i in facts.stopped else INF
        ends = [end for begin, end in zip(at, at[1:]) if begin < stop]
        off = facts.contract.duration(c.size) / 2
        known[c.i] = Transfer(c.t_in, ends[-1] if ends else c.t_in,
                              at[-1] - off, at[-1] + c.t_out - c.t_in + off, at[-1] - off)
    return known


@dataclass(frozen=True)
class Sent:
    """One data unit on the line. Times are CPU cycles."""

    begin: float
    end: float
    margin: float
    """What the two times can be off by."""
    owner: int | None
    """Call.i of the request whose data it shows. None: the data of no request,
    or it is damaged."""
    place: int | None
    """Its place in the request. None: it shows no place."""


def by_wire(facts: Round, line: list[Sent]) -> dict[int, Transfer]:
    """What the observer measured. `line`: the data units in the order of time."""
    known = {}
    for c in facts.starts:
        mine = [unit for unit in line if unit.owner == c.i]
        if not mine:
            if c in facts.taken:
                known[c.i] = Transfer(INF, INF, -INF, -INF, INF)
            continue
        complete = {unit.place for unit in mine} >= set(range(c.size))
        last, margin = mine[-1].end, mine[-1].margin
        known[c.i] = Transfer(mine[0].begin, last, last - margin, last + margin, last - margin if complete else INF)
    return known


# ---- oracle: do the two records tell one story? ------------------------------

def judge(contract: Contract, calls: list[Call], notes: list[Note], evidence, line: list[Sent] | None = None) -> list[str]:
    """Return the broken promises of one round; none means no problem.

    A round has two records: what the device did, and what the driver said. Both
    have to fit one course of events that the documentation allows. For every
    driver this is the life of a request: a call is accepted, its data goes onto
    the line unit by unit, it ends when all of it is there or when a stop ends it
    early, and the driver tells this. Three questions follow:

        line   Is every data unit on the line the data of an accepted request, and is it all there?
        said   Is what the driver says true for the device at that time?
        end    Does the driver tell the end of every accepted request exactly once?

    `evidence(facts)` returns the Transfer of each request. `line`: the data
    units that the observer saw; None: the evidence does not show the line, and
    the first question cannot be asked.

    There can be more than one course of events to try: for each reading of what
    the documentation leaves open, and for each order in which the calls can have
    taken effect. One that fits is enough. If none does, the result is what is
    wrong in the one that comes nearest.
    """
    best = None
    for reading in readings(contract):
        for order in orders(reading, calls, notes):
            facts = Round(reading, order, notes)
            bad = said(facts, evidence(facts), line) | told_once(facts) | (set() if line is None else on_line(facts, line))
            if best is None or len(bad) < len(best):
                best = bad
            if not best:
                return []
    return sorted(best)


def readings(contract: Contract) -> list[Contract]:
    """The contract, or, where it leaves open what reports the end of a stop,
    one contract for each possibility."""
    for i, call in enumerate(contract.calls):
        if isinstance(call, Stop) and call.reports is None:
            return [reading for reports in REPORTS for reading in
                    readings(replace(contract, calls=(*contract.calls[:i], replace(call, reports=reports), *contract.calls[i + 1:])))]
    return [contract]


def orders(contract: Contract, calls: list[Call], notes: list[Note]):
    """The orders in which the calls can have taken effect.

    A call takes effect at one moment between its entry and its return. A call
    in a callback can lie inside another one, and then either can have come
    first. An order is given as the calls with times that do not overlap: an
    outer call keeps one of the parts that the calls inside it leave of its time.
    Once a callback has told the end of a stop, the stop has taken effect.
    """
    parts = []
    for o in calls:
        inner = sorted((c for c in calls if o.t_in < c.t_in and c.t_out < o.t_out), key=lambda c: c.t_in)
        inner = [c for c in inner if not any(d.t_in < c.t_in and c.t_out < d.t_out for d in inner)]     # directly inside
        begins, ends = [o.t_in, *(c.t_out for c in inner)], [*(c.t_in for c in inner), o.t_out]
        if isinstance(contract.calls[o.kind], Stop):
            for n, c in enumerate(inner):
                before = [note for note in notes if o.t_in <= note.t <= c.t_in]
                if before and max(before, key=lambda note: note.t).kind in contract.cut:
                    begins = begins[:n + 1]
                    break
        parts.append([replace(o, t_in=begin, t_out=end) for begin, end in zip(begins, ends)])
    for order in product(*parts):
        yield sorted(order, key=lambda c: c.t_in)


def on_line(facts: Round, line: list[Sent]) -> set[str]:
    """Is every data unit on the line the data of an accepted request, and is it all there?

    The data units of an accepted request come in order, each once, with nothing
    in between: all of them, or the first ones if a stop has ended it. None of
    them begins after the driver has told that the request has ended; a unit
    that has begun before may run out. There is no other data. What a stop does
    to the unit that is on the line at that moment, and to data that the driver
    has reported as taken, no documentation says, so it may be damaged or missing.
    """
    bad, taken = set(), facts.contract.taken
    if any(unit.owner is None and not facts.cut_by(unit.begin - unit.margin, unit.end + unit.margin) for unit in line):
        bad.add("line: data of no request")
    parts = [owner for owner, _ in groupby(unit.owner for unit in line if unit.owner is not None)]
    if len(parts) > len(set(parts)):
        bad.add("line: data of two requests mixed")
    for c in facts.starts:
        mine, first = [unit for unit in line if unit.owner == c.i], facts.first(c.i)
        if c not in facts.taken:
            if mine:
                bad.add("line: data of a refused request")
            continue
        places = [unit.place for unit in mine if unit.place is not None]
        each = list(dict.fromkeys(places))
        handed = first is not None and first.kind in taken      # the driver has told that it took all data
        stopped = c.i in facts.stopped or handed and any(s.t_in > c.t_in for s in facts.stops)
        if set(each) != set(range(len(each) if stopped else c.size)):
            bad.add("line: data missing")
        if len(places) > len(each):
            bad.add("line: data repeated")
        if each != sorted(each):
            bad.add("line: data out of order")
        if first is not None and not handed and any(first.t < unit.begin - unit.margin for unit in mine):
            bad.add("line: data after the end of its request was told")
    return bad


def said(facts: Round, known: dict[int, Transfer], line: list[Sent] | None) -> set[str]:
    """Is what the driver says true for the device at that time?

    A return value speaks of some moment of its call, and a notification of the
    moment at which it comes. It is false if it holds at no such moment. Where
    the evidence leaves it open, for example because the data of a request ends
    during the call, there is no verdict.

        return value    how many requests are in work: a start is accepted with fewer than
                        `capacity` and refused with that many, a stop is accepted with at least
                        one and refused with none, a query answers busy with at least one and
                        idle with none
        whole           all data of the request is on the line
        cut             a stop ended the request; where the report speaks of the request and
                        names no amount, also: before all its data was on the line
        flushed         all data of all requests so far is on the line
        an amount       so many data units of the request are on the line
    """
    contract, bad = facts.contract, set()

    def over(r: Call, t: float) -> bool:
        """For the driver request `r` has ended before `t`, whatever the device
        still does: a stop was accepted, or all its data was reported as taken."""
        stop, first = facts.stopped.get(r.i), facts.first(r.i)
        return stop is not None and stop.t_in < t or first is not None and first.kind in contract.taken and first.t < t

    for c in facts.calls:
        if c.rc == NOT_MADE:
            continue
        rule, before = facts.rule[c.i], [r for r in facts.taken if r.t_out <= c.t_in]
        least = sum(c.t_out < known[r.i].lo and not over(r, c.t_out) for r in before)
        """Requests that are in work during the whole call."""
        most = sum(not (facts.reported(r.i, c.t_in) and (over(r, c.t_in) or known[r.i].hi < c.t_in)) for r in before)
        """Requests that can be in work at some moment of the call."""
        if isinstance(rule, Query):
            moving = any(not facts.reported(r.i, c.t_in) or known[r.i].hi >= c.t_in for r in before)
            if c.rc == rule.busy and not moving:
                bad.add("said: busy, but no request is in work")
            elif c.rc == rule.idle and least:
                bad.add("said: idle, but a request is in work")
            continue
        if isinstance(rule, Start):
            name, refusal, room = "start", rule.full, contract.capacity or 1
            low, high = (0, room - 1 if contract.capacity else INF) if c.rc == rule.ok else (room, INF)
        else:
            name, refusal = "stop", rule.idle
            low, high = (1, INF) if c.rc == rule.ok else (0, 0)
        if c.rc == rule.ok:
            if (high < least or most < low) and refusal not in (None, c.rc):
                bad.add(f"said: {name} accepted, had to be refused")
        elif high < least or most < low:
            bad.add(f"said: {name} refused, had to be accepted")
        elif refusal not in (None, c.rc):
            bad.add(f"said: {name} refused with another code")

    for c in facts.taken:
        first, stop = facts.first(c.i), facts.stopped.get(c.i)
        if first is None:
            continue
        sizes = range(c.size, c.size + 1)
        if first.kind in contract.whole:
            if first.t < known[c.i].whole:
                bad.add("said: complete, before all data was transferred")
        elif first.kind not in contract.taken:
            sizes = range(c.size + 1)
            if stop is None:
                bad.add("said: ended early, but nothing stopped it")
            elif (first.kind in contract.cut and first.amount is None and facts.rule[stop.i].reports == "request"
                  and known[c.i].whole < INF and known[c.i].hi < stop.t_in):
                bad.add("said: ended early, but all data was transferred before the stop")
            if line is not None:
                there = len({unit.place for unit in line if unit.owner == c.i} - {None})
                cut = sum(unit.owner is None and facts.cut_by(unit.begin - unit.margin, unit.end + unit.margin) is stop
                          for unit in line)             # a damaged unit can count or not
                sizes = range(there, there + cut + 1)
        if first.amount is not None and first.amount not in sizes:
            bad.add("said: wrong amount")

    for t in facts.flushes:
        if any(t < known[r.i].whole for r in facts.taken
               if r.t_out <= t and not (r.i in facts.stopped and facts.stopped[r.i].t_in < t)):
            bad.add("said: flushed, before all data was transferred")
    return bad


def told_once(facts: Round) -> set[str]:
    """Does the driver tell the end of every accepted request exactly once?

    The same holds for `flushed`: it comes after the last request, and not
    without one since it came before."""
    contract, rule, taken = facts.contract, facts.rule, facts.taken
    bad = {"end: reported without an open request"} if facts.stray else set()
    early = [n.t for n in facts.notes if n.kind in contract.cut]
    if any(sum(t >= s.t_in for t in early) < len(facts.answered) - k for k, s in enumerate(facts.answered)):
        bad.add("end: stop accepted, never reported")
    for c in facts.starts:
        if c not in taken:
            if facts.ends[c.i]:
                bad.add("end: reported for a refused request")
        elif not facts.ends[c.i]:
            bad.add("end: never reported")
        elif len(facts.ends[c.i]) > 1:
            bad.add("end: reported more than once")
    last = -INF
    for t in facts.flushes:
        fresh = [r for r in taken if last < r.t_out <= t]
        silent = [r for r in fresh if r.i in facts.stopped and rule[facts.stopped[r.i].i].reports == "return"
                  and facts.stopped[r.i].t_out <= t]
        if len(silent) == len(fresh):
            bad.add("end: flushed reported with nothing sent")
        last = t
    if contract.flushed and any(r.t_out > last and r.i not in facts.stopped
                                and not (facts.ends[r.i] and facts.first(r.i).kind in contract.cut) for r in taken):
        bad.add("end: flushed never reported")
    return bad


# ---- coverage: where did a call meet an earlier request? ---------------------

def cell(facts: Round, transfer: Transfer, i: int, t: float) -> int:
    """The state of request `i` at a moment, as a number from 1 to 9:

                            no end told    told: complete    told: cut short
        data not begun           1               2                  3
        data moving              4               5                  6
        data ended               7               8                  9

    The row is what the device does with the request, the column what the
    driver has told the caller about its end. A cell says where a call met the
    request. Whether the driver was right there is the oracle's part.
    """
    row = 0 if t < transfer.begin else 1 if t < transfer.end else 2
    told = next((note for note in facts.ends[i] if note.t < t), None)
    done = facts.contract.whole + facts.contract.taken
    return 3 * row + (0 if told is None else 1 if told.kind in done else 2) + 1


def combinations(facts: Round, known: dict[int, Transfer]) -> set[tuple]:
    """The state combinations that a round shows: for each call and each request
    accepted before it, the kinds of the two calls, where the call was made,
    whether the driver accepted it, and the cell of the request at the entry of
    the call and at its return."""
    return {(r.kind, c.kind, c.place, c.inside, c.rc == facts.rule[c.i].ok,
             cell(facts, known[r.i], r.i, c.t_in), cell(facts, known[r.i], r.i, c.t_out))
            for c in facts.calls for r in facts.taken if r.t_out <= c.t_in}


# ---- test cases and their mutation ------------------------------------------

CALLS_MIN, CALLS_MAX = 2, 8
IN_CALLBACK = -1
"""Stands for the masked cycles of a call that is made in a callback."""
SEEDS = 8
"""Cases that every campaign begins with."""
SHAPES = ((Start, Start), (Start, Stop), (Start, Stop, Start))
"""The first of them: a request meets a request, a stop meets a request, a
request follows a stopped one. The others are random."""


@dataclass(frozen=True)
class Case:
    """A test case: a clock rate and some calls, each (kind, size, gap, masked).

    The gap is in CPU cycles from the last return of a call before it, 0 for the
    first call. Interrupts are masked for the last `masked` cycles of the gap and during
    the call. With IN_CALLBACK the call is made in the first callback that comes
    after the entry of the call before, or after its return if that is not a start,
    and the gap counts from that callback.
    """

    speed: int
    steps: tuple[tuple[int, int, int, int], ...]


def reach(contract: Contract, hz: int, speed: int, steps) -> float:
    """Longest gap to draw for a case: 1.25 times its largest request, in cycles."""
    return 1.25 * hz / speed * contract.duration(max([step[1] for step in steps] + [1]))


def any_call(rng, contract: Contract, kind: int | None = None) -> tuple[int, int]:
    """A call as (kind, size), of a random kind if none is given. The sizes are
    spread evenly over their orders of magnitude."""
    kind = rng.randrange(len(contract.calls)) if kind is None else kind
    call = contract.calls[kind]
    return kind, round(call.most ** rng.random()) if isinstance(call, Start) else 0


def timed(step: tuple, gap: int) -> tuple[int, int, int, int]:
    """The step with another gap. The masked cycles lie inside the gap."""
    kind, size, _, masked = step
    gap = max(gap, 1) if masked > 0 else gap
    return kind, size, gap, min(masked, gap)


def any_gap(rng, high: float, masked: int) -> int:
    """A random gap up to `high`: spread evenly, and for a call in a callback
    spread evenly over its orders of magnitude, because a callback is short."""
    return round(high ** rng.random() if masked == IN_CALLBACK else rng.uniform(0, high))


def any_step(rng, contract: Contract, call: tuple[int, int], high: float, gap: int | None = None) -> tuple[int, int, int, int]:
    """The call in a random place, after `gap` or a random gap up to `high`. The
    masked cycles are spread evenly over their orders of magnitude, up to the
    whole gap."""
    place = rng.choice(contract.places[call[0]] if contract.places else PLACES)
    masked = IN_CALLBACK if place == CALLBACK else 0
    gap = any_gap(rng, high, masked) if gap is None else gap
    return timed((*call, 0, max(1, round(gap ** rng.random())) if place == MASKED else masked), gap)


def new_case(rng, contract: Contract, hz: int, kinds=None) -> Case:
    """A random speed and calls of the given kinds in the main program, or 2 to 8
    calls of random kinds in random places, with random sizes at random gaps.
    `hz`: CPU clock."""
    speed = rng.choice(contract.speeds)
    calls = [any_call(rng, contract, kind) for kind in kinds or [None] * rng.randint(CALLS_MIN, CALLS_MAX)]
    high = reach(contract, hz, speed, calls)
    return Case(speed, ((*calls[0], 0, 0), *((*call, any_gap(rng, high, 0), 0) if kinds else any_step(rng, contract, call, high)
                                             for call in calls[1:])))


def first_cases(rng, contract: Contract, hz: int) -> list[Case]:
    """The cases that every campaign begins with: one for each of SHAPES that
    the calls of the contract allow, then random ones."""
    cases = []
    for shape in SHAPES:
        kinds = [[kind for kind, call in enumerate(contract.calls) if isinstance(call, sort)] for sort in shape]
        if all(kinds):
            cases.append(new_case(rng, contract, hz, [rng.choice(options) for options in kinds]))
    return cases + [new_case(rng, contract, hz) for _ in range(SEEDS - len(cases))]


def retime(rng, contract: Contract, hz: int, case: Case) -> Case:
    """Move one call to a random time."""
    n = rng.randrange(1, len(case.steps))
    gap = any_gap(rng, reach(contract, hz, case.speed, case.steps), case.steps[n][3])
    return Case(case.speed, (*case.steps[:n], timed(case.steps[n], gap), *case.steps[n + 1:]))


def change(rng, contract: Contract, hz: int, case: Case) -> Case:
    """Random mutation: another size, another gap, another place or another speed."""
    sized = [n for n, step in enumerate(case.steps) if isinstance(contract.calls[step[0]], Start)]
    what = rng.choice(["gap", "place"] + ["size"] * bool(sized) + ["speed"] * (len(contract.speeds) > 1))
    if what == "gap":
        return retime(rng, contract, hz, case)
    if what == "speed":
        return Case(rng.choice([speed for speed in contract.speeds if speed != case.speed]), case.steps)
    n = rng.choice(sized) if what == "size" else rng.randrange(1, len(case.steps))
    kind, size, gap, masked = case.steps[n]
    if what == "size":
        step = kind, round(contract.calls[kind].most ** rng.random()), gap, masked
    else:
        step = any_step(rng, contract, (kind, size), reach(contract, hz, case.speed, case.steps))
    return Case(case.speed, (*case.steps[:n], step, *case.steps[n + 1:]))


def sequence(rng, contract: Contract, hz: int, case: Case) -> Case:
    """Sequence mutation: add a call, remove one or replace one."""
    steps = list(case.steps)
    what = rng.choice(["replace"] + ["add"] * (len(steps) < CALLS_MAX) + ["remove"] * (len(steps) > CALLS_MIN))
    n = rng.randrange(len(steps) + (what == "add"))
    if what == "remove":
        del steps[n]
    elif what == "replace":
        steps[n] = any_step(rng, contract, any_call(rng, contract), 0, steps[n][2])
    else:
        steps.insert(n, (*any_call(rng, contract), 0, 0))
        k = max(n, 1)                           # the new call, or the call that was the first
        steps[k] = any_step(rng, contract, steps[k][:2], reach(contract, hz, case.speed, steps))
    steps[0] = (*steps[0][:2], 0, 0)            # nothing comes before the first call
    return Case(case.speed, tuple(steps))


def marks(facts: Round, known: dict[int, Transfer], clock: float, k: int) -> list[float]:
    """The key moments of the requests before call `k` in a round: their data
    begins, their data ends, the driver tells their end.

    A request that call `k` or a later call has stopped is taken as if it had
    run to its end, computed from where its data began: moving call `k` moves
    that stop, and with it the end that was measured. `clock`: cycles of one clock.
    """
    found = []
    for r in facts.taken:
        if r.i < k:
            transfer, stop = known[r.i], facts.stopped.get(r.i)
            if stop is not None and stop.i >= k:
                found += [transfer.begin, transfer.begin + clock * facts.contract.duration(r.size)]
            else:
                found += [transfer.begin, transfer.end, *(note.t for note in facts.ends[r.i][:1])]
    return [t for t in found if abs(t) < INF]


def expected(contract: Contract, clock: float, case: Case, begins: dict[int, float], k: int) -> list[float]:
    """The key moments of the requests before call `k` as theory expects them
    for a case that has not run like this: each request takes the computed time
    of its data. `begins`: call -> where its data begins."""
    return [t for n, step in enumerate(case.steps[:k]) if n in begins
            for t in (begins[n], begins[n] + clock * contract.duration(step[1]))]


def aim(rng, case: Case, calls: list[tuple[float, float]], moments: list[list[float]]) -> Case | None:
    """Boundary mutation: move one call next to a key moment of an earlier
    request. `calls`: entry and return of each call; `moments`: for each call
    the key moments to choose from. The moment then falls at a random place
    from one length of the call before the call to one length after it.
    None: there is no key moment."""
    targets = [(k, t) for k in range(1, len(case.steps)) for t in moments[k]]
    if not targets:
        return None
    k, t = rng.choice(targets)
    t_in, t_out = calls[k]
    gap = max(0, round(case.steps[k][2] + t - t_in - rng.uniform(t_in - t_out, 2 * (t_out - t_in))))
    return Case(case.speed, (*case.steps[:k], timed(case.steps[k], gap), *case.steps[k + 1:]))


class Entry:
    """A saved case with its round."""

    def __init__(self, case: Case, facts: Round, known: dict[int, Transfer]):
        self.case, self.facts, self.known = case, facts, known


class Fuzzer:
    """Chooses the next test case.

    kept    A case whose round shows a new state combination or a new set of
            broken promises is saved, and the next case is a mutation of a saved
            one. Without it every case is new and random.
    aimed   The time of a call is chosen next to a key moment of an earlier
            request. With saved cases the moments are those measured in the
            round of the saved case, or those that theory expects where the
            case differs from that round. Without saved cases theory alone
            gives them. Without `aimed` the time is random.

    The first cases are the same for every setting.
    """

    def __init__(self, rng, contract: Contract, hz: int, kept: bool = True, aimed: bool = True):
        self.rng, self.contract, self.hz, self.kept, self.aimed = rng, contract, hz, kept, aimed
        self.first = first_cases(rng, contract, hz)
        self.saved: dict[tuple, Entry] = {}
        """State combination, or set of broken promises -> the first case that showed it."""
        self.lengths: dict[int, float] = {}
        """Kind of call -> cycles that the last call of this kind took."""
        self.count = 0

    def next(self) -> tuple[Case, str]:
        """The next case and how it was made."""
        self.count += 1
        rng, contract, hz = self.rng, self.contract, self.hz
        if self.count <= SEEDS:
            return self.first[self.count - 1], "new"
        cases = list({id(entry): entry for entry in self.saved.values()}.values())
        if not self.kept or not cases:
            case = new_case(rng, contract, hz)
            return (self.planned(case) if self.aimed and not self.kept else case), "new"
        parent = rng.choice(cases)
        how = rng.choice(["time", "change", "sequence"])
        if how == "sequence":
            return sequence(rng, contract, hz, parent.case), how
        if how == "time":
            return (self.placed(parent.case, parent) if self.aimed else retime(rng, contract, hz, parent.case)), how
        case = change(rng, contract, hz, parent.case)
        same = (case.speed, [(step[1], step[3]) for step in case.steps]) == \
            (parent.case.speed, [(step[1], step[3]) for step in parent.case.steps])
        return (case if same or not self.aimed else self.placed(case, parent)), how

    def planned(self, case: Case) -> Case:
        """A case that has not run, with one call placed by what theory expects:
        every request begins with its call, and a call takes as long as the
        last call of its kind did."""
        calls, t = [], 0
        for kind, _, gap, _ in case.steps:
            calls.append((t + gap, t + gap + self.lengths.get(kind, 0)))
            t = calls[-1][1]
        begins = {n: calls[n][0] for n, step in enumerate(case.steps) if isinstance(self.contract.calls[step[0]], Start)}
        clock = self.hz / case.speed
        return aim(self.rng, case, calls, [expected(self.contract, clock, case, begins, k)
                                           for k in range(len(case.steps))]) or case

    def placed(self, case: Case, parent: Entry) -> Case:
        """A case with one call placed by the round of its parent: by the
        moments measured there if it is the parent's case, else by the moments
        that theory expects from where the data began there."""
        facts, known, clock = parent.facts, parent.known, self.hz / case.speed
        if case == parent.case:
            moments = [marks(facts, known, clock, k) for k in range(len(case.steps))]
        else:
            begins = {r.i: known[r.i].begin for r in facts.taken if abs(known[r.i].begin) < INF}
            moments = [expected(self.contract, clock, case, begins, k) for k in range(len(case.steps))]
        aimed = aim(self.rng, case, [(c.t_in, c.t_out) for c in facts.calls], moments)
        return aimed or (retime(self.rng, self.contract, self.hz, case) if case == parent.case else case)

    def seen(self, case: Case, facts: Round, known: dict[int, Transfer], broken=()) -> int:
        """Take in the round of a case and what the oracle found in it. Returns
        how many state combinations and sets of broken promises it is the first
        to show."""
        self.lengths.update({c.kind: c.t_out - c.t_in for c in facts.calls})
        if not self.kept:
            return 0
        new = (combinations(facts, known) | ({tuple(broken)} if broken else set())) - set(self.saved)
        self.saved.update(dict.fromkeys(new, Entry(case, facts, known)))
        return len(new)
