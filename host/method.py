"""The method (docs/method.md): what a problem is, and which moment to try next.

It is the same for every driver. A driver enters only as data: its Contract
from host/contracts.py, and the calls and notifications its adapter reports.
Results of different drivers are comparable only with the same method, so a
change here means running every driver again.
"""

from __future__ import annotations

from bisect import insort
from dataclasses import dataclass, replace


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


REPORTS = ("request", "stop", "return")


@dataclass(frozen=True)
class Contract:
    """One driver interface."""

    calls: tuple[Start | Stop, ...]
    """In the order of the adapter's list."""
    whole: str
    """Notifications that say: all data was transferred."""
    cut: str
    """Notifications that say: ended early."""
    capacity: int | None
    """Requests open at the same time. None: not documented."""
    clocks: tuple[int, int]
    """Shortest request in clocks of the speed: fixed part, part per data unit."""
    speeds: tuple[int, ...]
    """Clock rates to test, in Hz."""

    def duration(self, size: int) -> int:
        """Clocks that a request of `size` units takes at least."""
        return self.clocks[0] + self.clocks[1] * size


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


@dataclass(frozen=True)
class Note:
    """One notification of the driver."""

    kind: str
    owner: int | None
    """Call.i of the request it names. None: it names none."""
    amount: int | None
    """Units it reports. None: it reports none."""
    t: int


# ---- oracle: which promises did the driver break? ---------------------------

def judge(contract: Contract, calls: list[Call], notes: list[Note], clock: float) -> list[str]:
    """Return the broken promises of one round; none means no problem.

    1. Every answer is right for at least one state the device can be in.
    2. Every accepted request ends exactly once, and what is reported is true.

    `clock` is the shortest duration of one clock of the speed, in CPU cycles.
    """
    for i, call in enumerate(contract.calls):
        if isinstance(call, Stop) and call.reports is None:     # only what is wrong in every reading
            readings = [replace(contract, calls=(*contract.calls[:i], replace(call, reports=reports),
                                                 *contract.calls[i + 1:])) for reports in REPORTS]
            return min((judge(reading, calls, notes, clock) for reading in readings), key=len)
    bad = set()
    rule = {c.i: contract.calls[c.kind] for c in calls}
    starts = [c for c in calls if isinstance(rule[c.i], Start)]
    taken = [c for c in starts if c.rc == rule[c.i].ok]
    stops = [c for c in calls if isinstance(rule[c.i], Stop) and c.rc == rule[c.i].ok]
    answered = [c for c in stops if rule[c.i].reports == "stop"]
    earliest = {c.i: c.t_in + contract.duration(c.size) * clock for c in starts}

    # Give every report of an end to its request.
    ends: dict[int, list[Note]] = {c.i: [] for c in starts}
    cuts = 0
    reports = [(n.t, n) for n in notes] + [(s.t_out, s) for s in stops if rule[s.i].reports == "return"]
    for t, report in sorted(reports, key=lambda r: r[0]):
        if isinstance(report, Call):
            for c in taken:
                if c.t_in < report.t_in and not ends[c.i]:
                    ends[c.i].append(Note("stop", c.i, None, t))
            continue
        cuts += report.kind in contract.cut
        owner = report.owner
        if owner is None:
            owner = next((c.i for c in taken if c.t_in <= t and not ends[c.i]), None)
        if owner in ends:
            ends[owner].append(report)
        elif owner is not None or report.kind not in contract.cut or cuts > sum(s.t_in <= t for s in answered):
            bad.add("end: reported without an open request")

    def open_at(t: int) -> list[Call]:
        """Requests that are accepted and not yet reported as ended."""
        return [c for c in taken if c.t_out <= t and not any(n.t < t for n in ends[c.i])]

    stopped: dict[int, int] = {}
    for s in stops:
        for c in open_at(s.t_in):
            stopped.setdefault(c.i, s.t_in)

    # 1. The answers.
    for c in calls:
        maybe = open_at(c.t_in)
        surely = [r for r in taken if r.t_out <= c.t_in and c.t_out < earliest[r.i]
                  and stopped.get(r.i, c.t_in) >= c.t_in]
        if isinstance(rule[c.i], Start):
            name, refusal = "start", rule[c.i].full
            must_take = len(maybe) < (contract.capacity or 1)
            must_refuse = contract.capacity is not None and len(surely) >= contract.capacity
        else:
            name, refusal = "stop", rule[c.i].idle
            must_take, must_refuse = bool(surely), not maybe
        if c.rc == rule[c.i].ok:
            if must_refuse and refusal not in (None, c.rc):
                bad.add(f"answer: {name} accepted, had to be refused")
        elif must_take:
            bad.add(f"answer: {name} refused, had to be accepted")
        elif refusal is not None and c.rc != refusal:
            bad.add(f"answer: {name} refused with another code")

    # 2. The ends.
    early = [n.t for n in notes if n.kind in contract.cut]
    if any(sum(t >= s.t_in for t in early) < len(answered) - k for k, s in enumerate(answered)):
        bad.add("end: stop accepted, never reported")
    for c in starts:
        if c not in taken:
            if ends[c.i]:
                bad.add("end: reported for a refused request")
            continue
        if not ends[c.i]:
            bad.add("end: never reported")
            continue
        if len(ends[c.i]) > 1:
            bad.add("end: reported more than once")
        first = ends[c.i][0]
        if c.i in stopped:
            if first.amount is not None and first.amount > c.size:
                bad.add("end: wrong amount")
        else:
            if first.kind not in contract.whole:
                bad.add("end: early without a stop")
            if first.amount is not None and first.amount != c.size:
                bad.add("end: wrong amount")
            if first.t < earliest[c.i]:
                bad.add("end: reported before it is possible")
    return sorted(bad)


# ---- heuristic: which moment to try next? -----------------------------------

def outcome(calls: list[Call], notes: list[Note]) -> tuple[tuple, tuple]:
    """Order of all calls, returns and notifications; duration of each call."""
    marks = [(n.t, n.kind, str(n.owner)) for n in notes]
    for c in calls:
        marks += [(c.t_in, "call", str(c.i)), (c.t_out, "return", f"{c.i}:{c.rc}")]
    return tuple(m[1:] for m in sorted(marks)), tuple(c.t_out - c.t_in for c in calls)


def order(a, b) -> int:
    """1 if the events of two outcomes have a different order."""
    return int(a[0] != b[0])


def took(a, b) -> int:
    """Difference of the call durations of two outcomes, in cycles."""
    return sum(abs(x - y) for x, y in zip(a[1], b[1]))


class Search:
    """Chooses the moment of one call, from what happened at the moments before.

    An interrupt that moves across a call shows in one of two signs: the order
    of events changes, or the call takes a different time. Odd rounds try any
    moment. Even rounds try a moment between two neighbours that differ, looking
    at the two signs by turns; a pair is the likelier, the farther its moments
    lie apart and the more they differ.
    """

    def __init__(self, rng, high: float, signs=(order, took)):
        self.rng, self.high, self.signs = rng, high, signs
        self.points: list[tuple[float, tuple]] = []

    def choose(self, i: int) -> float:
        """Moment of round `i`, counted from 0."""
        if i % 2 == 0 and self.signs:
            sign = self.signs[i // 2 % len(self.signs)]
            pairs = [(a, b, (b - a) * sign(p, q))
                     for (a, p), (b, q) in zip(self.points, self.points[1:])]
            weights = [weight for _, _, weight in pairs]
            if any(weights):
                left, right, _ = self.rng.choices(pairs, weights)[0]
                return self.rng.uniform(left, right)
        return self.rng.uniform(0, self.high)

    def seen(self, moment: float, what: tuple) -> None:
        """Record the outcome at a moment."""
        insort(self.points, (moment, what))


SIGNS = {"search": (order, took), "order": (order,), "took": (took,), "random": ()}
"""Signs of the method and, for comparison, of its parts and of random moments."""


# ---- test cases: any calls in any order -------------------------------------

CALLS_MIN, CALLS_MAX = 2, 4


def new_case(rng, contract: Contract) -> tuple[int, list[tuple[int, int]]]:
    """Return a random speed and 2 to 4 random calls as (kind, size).

    The sizes are spread evenly over their orders of magnitude.
    """
    calls = []
    for _ in range(rng.randint(CALLS_MIN, CALLS_MAX)):
        kind = rng.randrange(len(contract.calls))
        call = contract.calls[kind]
        calls.append((kind, round(call.most ** rng.random()) if isinstance(call, Start) else 0))
    return rng.choice(contract.speeds), calls
