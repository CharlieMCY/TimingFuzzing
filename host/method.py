"""The test cases of the five methods, and what a round shows a method (docs/method.md).

A test case is the speed of the round and its calls, in the fields that the
record keeps of them (docs/record.md):

    {"speed": hz, "calls": [{"call": name, "size": n, "data": value or None,
                             "place": "main" | "masked" | "callback", "gap": cycles, "masked": cycles}, ...]}

This module makes and mutates cases and reads a round as key moments, cells and
state combinations. It talks to no board: host.campaign runs the cases.
"""

from __future__ import annotations

from host import oracle

INF = float("inf")
CALLS_MIN, CALLS_MAX = 2, 8
FIRST = 8
"""Cases that every method begins with."""
SHAPES = (("start", "start"), ("start", "stop"), ("start", "stop", "start"))
"""The first of them: a start that meets a request, a stop that meets a request,
a start after a stopped request. The others are random."""
PLACES = ("main", "masked", "callback")


class Form:
    """What a method knows of a driver besides its contract: its form in
    configs/bench.json, and the cycles of the target in a second."""

    def __init__(self, form: dict, contract: dict, hz: int):
        self.speeds, self.most, self.data, self.clocks, self.hz = form["speeds"], form["most"], form["data"], form.get("clocks"), hz
        self.calls = {call["call"]: call["type"] for call in contract["calls"]}

    def named(self, kind: str) -> list[str]:
        return [name for name, found in self.calls.items() if found == kind]

    def units(self, speed: int, size: int, data: int | None) -> list[tuple[float, float]]:
        """The computed begin and end of each data unit of a request, in cycles
        after the begin of its call."""
        bit = self.hz / speed
        if self.clocks is None:                 # a timer: one unit of as many clocks as the value of its data
            return [(0.0, (data or 0) * bit)]
        return [((self.clocks[0] + self.clocks[1] * n) * bit, (self.clocks[0] + self.clocks[1] * (n + 1)) * bit) for n in range(size)]

    def time(self, speed: int, size: int, data: int | None) -> float:
        """The computed time of a request, in cycles."""
        return self.units(speed, max(size, 1), data)[-1][1]

    def reach(self, speed: int, calls: list[dict]) -> float:
        """Longest gap to draw for a case: 1.25 times the computed time of its
        largest request; without a start, of the smallest request that there is."""
        times = [self.time(speed, call["size"], call["data"]) for call in calls if self.calls[call["call"]] == "start"]
        return 1.25 * max(times or [self.time(speed, 1, self.data and self.data[0])])


# ---- new cases ---------------------------------------------------------------

def any_data(rng, form: Form, calls: list[dict]) -> int | None:
    """A value for the data of a start that no start of `calls` has."""
    if form.data is None:
        return None
    used = {call["data"] for call in calls}
    return rng.choice([value for value in range(form.data[0], form.data[1] + 1) if value not in used])


def any_call(rng, form: Form, calls: list[dict], name: str | None = None) -> dict:
    """A call, of a random kind if none is named, in the main program without a
    gap. The sizes are spread evenly over their orders of magnitude."""
    name = rng.choice(list(form.calls)) if name is None else name
    start = form.calls[name] == "start"
    return {"call": name, "size": round(form.most ** rng.random()) if start else 0,
            "data": any_data(rng, form, calls) if start else None, "place": "main", "gap": 0, "masked": 0}


def any_gap(rng, high: float, place: str) -> int:
    """A random gap up to `high`: spread evenly, and for a call in a callback
    spread evenly over its orders of magnitude, because a callback is short."""
    return round(max(high, 1) ** rng.random() if place == "callback" else rng.uniform(0, high))


def timed(call: dict, gap: int) -> dict:
    """The call with another gap. The masked cycles lie inside the gap."""
    gap = max(gap, 1) if call["place"] == "masked" else gap
    return {**call, "gap": gap, "masked": min(max(call["masked"], 1), gap) if call["place"] == "masked" else 0}


def placed(rng, call: dict, high: float, gap: int | None = None) -> dict:
    """The call in a random place, after `gap` or a random gap up to `high`.
    The masked cycles are spread evenly over their orders of magnitude, up to
    the whole gap."""
    place = rng.choice(PLACES)
    gap = any_gap(rng, high, place) if gap is None else gap
    gap = max(gap, 1) if place == "masked" else gap
    return {**call, "place": place, "gap": gap, "masked": max(1, round(gap ** rng.random())) if place == "masked" else 0}


def new_case(rng, form: Form, kinds=None) -> dict:
    """A random speed and calls of the given kinds in the main program, or 2 to
    8 calls of random kinds in random places, with random sizes at random gaps."""
    speed, calls = rng.choice(form.speeds), []
    for kind in kinds or [None] * rng.randint(CALLS_MIN, CALLS_MAX):
        calls.append(any_call(rng, form, calls, kind and rng.choice(form.named(kind))))
    high = form.reach(speed, calls)
    return {"speed": speed, "calls": [calls[0]] + [timed(call, any_gap(rng, high, "main")) if kinds else placed(rng, call, high)
                                                 for call in calls[1:]]}


def first_cases(rng, form: Form) -> list[dict]:
    """The cases that every method begins with: one for each of SHAPES that the
    calls of the contract allow, then random ones."""
    cases = [new_case(rng, form, shape) for shape in SHAPES if all(form.named(kind) for kind in shape)]
    return cases + [new_case(rng, form) for _ in range(FIRST - len(cases))]


# ---- mutations ---------------------------------------------------------------

def changed(case: dict, n: int, call: dict) -> dict:
    return {"speed": case["speed"], "calls": [*case["calls"][:n], call, *case["calls"][n + 1:]]}


def retime(rng, form: Form, case: dict) -> dict:
    """Move one call to a random time."""
    n = rng.randrange(1, len(case["calls"]))
    call = case["calls"][n]
    return changed(case, n, timed(call, any_gap(rng, form.reach(case["speed"], case["calls"]), call["place"])))


def change(rng, form: Form, case: dict) -> dict:
    """Random mutation: another size, another data, another gap, another place
    or another speed."""
    calls = case["calls"]
    starts = [n for n, call in enumerate(calls) if form.calls[call["call"]] == "start"]
    what = rng.choice(["gap", "place"] + ["size"] * bool(starts and form.most > 1) + ["data"] * bool(starts and form.data)
                      + ["speed"] * (len(form.speeds) > 1))
    if what == "gap":
        return retime(rng, form, case)
    if what == "speed":
        return {"speed": rng.choice([speed for speed in form.speeds if speed != case["speed"]]), "calls": calls}
    if what == "size":
        n = rng.choice(starts)
        return changed(case, n, {**calls[n], "size": round(form.most ** rng.random())})
    if what == "data":
        n = rng.choice(starts)
        return changed(case, n, {**calls[n], "data": any_data(rng, form, calls)})
    n = rng.randrange(1, len(calls))
    return changed(case, n, placed(rng, calls[n], form.reach(case["speed"], calls)))


def sequence(rng, form: Form, case: dict) -> dict:
    """Sequence mutation: add a call, remove one or replace one."""
    calls = list(case["calls"])
    what = rng.choice(["replace"] + ["add"] * (len(calls) < CALLS_MAX) + ["remove"] * (len(calls) > CALLS_MIN))
    n = rng.randrange(len(calls) + (what == "add"))
    if what == "remove":
        del calls[n]
    elif what == "replace":
        calls[n] = placed(rng, any_call(rng, form, calls[:n] + calls[n + 1:]), 0, calls[n]["gap"])
    else:
        calls.insert(n, any_call(rng, form, calls))
        k = max(n, 1)                           # the new call, or the call that was the first
        calls[k] = placed(rng, calls[k], form.reach(case["speed"], calls))
    calls[0] = {**calls[0], "place": "main", "gap": 0, "masked": 0}     # nothing comes before the first call
    return {"speed": case["speed"], "calls": calls}


# ---- what a round shows ------------------------------------------------------

def reading(record: dict, contract: dict) -> oracle.Round:
    """The record read with the contract, its calls in the order of the case."""
    contract = oracle.readings(contract)[0]
    return oracle.Round(record, contract, oracle.calls_of(record, contract))


def computed(record: dict, contract: dict, form: Form) -> list[dict]:
    """The data units of a round as they are computed and not observed, in the
    form of `wire` of the record: each request begins with the `begin` of its
    call and takes its computed time; after an accepted stop the data unit that
    has begun completes, and no more follow.

    The device makes a clock from a whole number of cycles, so a computed time
    is off by up to half a cycle for each clock; and when during its call a
    request begins, the computation does not say."""
    seen, units = reading({**record, "wire": None}, contract), []
    for r in seen.requests:
        stop = seen.stopped[r.i].begin if r.i in seen.stopped else INF
        for begin, end in form.units(record["speed"], r.size, r.data):
            if r.begin + begin < stop:
                units.append({"begin": r.begin + begin, "end": r.begin + end, "data": r.data,
                              "margin": end * record["speed"] / form.hz / 2 + r.end - r.begin})
    return sorted(units, key=lambda unit: unit["begin"])


def moments(seen: oracle.Round) -> dict[int, tuple[float, float]]:
    """For each request the moment at which its data begins and the moment at
    which it ends. With `wire`, by the data on the line; a request without data
    has neither. Without `wire`, by what the driver says: the data of a request
    moves until its first end and has ended after it."""
    found = {}
    for r in seen.requests:
        if seen.units is None:
            found[r.i] = (-INF, seen.ends[r.i][0].time if seen.ends[r.i] else INF)
        else:
            mine = seen.units[r.i]
            found[r.i] = (mine[0].begin, mine[-1].end) if mine else (INF, INF)
    return found


def cell(seen: oracle.Round, known: tuple[float, float], i: int, t: float) -> int:
    """The state of request `i` at a moment, as a number from 1 to 9:

                            no end told    told: complete    told: cut short
        data not begun           1               2                  3
        data moving              4               5                  6
        data ended               7               8                  9
    """
    row = 0 if t < known[0] else 1 if t < known[1] else 2
    told = next((end for end in seen.ends[i] if end.time < t), None)
    return 3 * row + (0 if told is None else 2 if told.meaning == "cut" else 1) + 1


def answer(c: oracle.Call) -> bool:
    """The driver has accepted the call; for a query, it has answered busy."""
    return c.value is not None and c.value == c.rule["return"]["busy" if c.type == "query" else "ok"]


def combinations(record: dict, seen: oracle.Round) -> set[tuple]:
    """The state combinations of a round: for each call and each request before
    it, the calls of the two, the place of the call, whether the driver accepted
    it, and the cell of the request at the begin of the call and at its end. A
    request of which it is not known whether a notification has ended it gives
    none from the time of that notification on."""
    known = moments(seen)
    return {(r.rule["call"], c.rule["call"], record["calls"][c.i]["place"], answer(c),
             cell(seen, known[r.i], r.i, c.begin), cell(seen, known[r.i], r.i, c.end))
            for c in seen.calls for r in seen.requests
            if r.end <= c.begin and not (r.i in seen.mixed and seen.mixed[r.i] <= c.end)}


def marks(seen: oracle.Round, form: Form, speed: int, k: int) -> list[float]:
    """The key moments of the requests before call `k` of a round: their data
    begins, their data ends, the driver tells their end.

    For a request that call `k` or a later call has stopped, the end of its
    data is the computed one, from where its data began: moving call `k` moves
    that stop, and with it the end that was measured."""
    known, found = moments(seen), []
    for r in seen.requests:
        if r.i < k:
            begin, end = known[r.i]
            stop = seen.stopped.get(r.i)
            if stop is not None and stop.i >= k:
                found += [begin, begin + form.time(speed, r.size, r.data)]
            else:
                found += [begin, end, *(e.time for e in seen.ends[r.i][:1] if e.known)]
    return [t for t in found if abs(t) < INF]


def expected(form: Form, case: dict, begins: dict[int, float], k: int) -> list[float]:
    """The computed key moments of the requests before call `k` of a case that
    has not run like this. `begins`: call -> where its request begins."""
    return [t for n, call in enumerate(case["calls"][:k]) if n in begins
            for t in (begins[n], begins[n] + form.time(case["speed"], call["size"], call["data"]))]


def aim(rng, case: dict, calls: list[tuple[float, float]], targets: list[list[float]]) -> dict | None:
    """Time mutation: move one call next to a key moment of an earlier request.
    `calls`: begin and end of each call; `targets`: for each call the key
    moments to choose from. The moment then falls at a random place from one
    length of the call before the call to one length after it. None: there is
    no key moment."""
    found = [(k, t) for k in range(1, len(case["calls"])) for t in targets[k]]
    if not found:
        return None
    k, t = rng.choice(found)
    begin, end = calls[k]
    gap = max(0, round(case["calls"][k]["gap"] + t - begin - rng.uniform(begin - end, 2 * (end - begin))))
    return changed(case, k, timed(case["calls"][k], gap))


# ---- the next case -----------------------------------------------------------

class Cases:
    """Makes the test cases of a method.

    kept    A case whose round shows a new state combination or a new set of
            broken promises is saved, and the next case is a mutation of a saved
            one. Without it every case is new and random.
    aimed   A call is placed next to a key moment of an earlier request. With
            saved cases the moments are those of the round of the saved case, or
            the computed ones where the case differs from that round. Without
            saved cases one call of each new case is placed by the computed ones.

    The first cases are the same for every setting.
    """

    def __init__(self, rng, form: Form, kept: bool, aimed: bool):
        self.rng, self.form, self.kept, self.aimed = rng, form, kept, aimed
        self.first = first_cases(rng, form)
        self.saved: dict[object, tuple[dict, dict, oracle.Round]] = {}
        """State combination, or set of broken promises -> the first case that
        showed it, with the record of its round and that record read."""
        self.lengths: dict[str, float] = {}
        """Call -> cycles that the last call of this name took."""
        self.count = 0

    def next(self) -> tuple[dict, str]:
        """The next case and how it was made."""
        self.count += 1
        rng, form = self.rng, self.form
        if self.count <= FIRST:
            return self.first[self.count - 1], "new"
        parents = list({id(entry[0]): entry for entry in self.saved.values()}.values())
        if not self.kept or not parents:
            case = new_case(rng, form)
            return (self.planned(case) if self.aimed and not self.kept else case), "new"
        parent = rng.choice(parents)
        how = rng.choice(["time", "random", "sequence"])
        if how == "sequence":
            return sequence(rng, form, parent[0]), how
        if how == "time":
            return (self.by_round(parent[0], parent) if self.aimed else retime(rng, form, parent[0])), how
        case = change(rng, form, parent[0])
        same = all(a == b for a, b in zip(self.shape(case), self.shape(parent[0])))
        return (case if same or not self.aimed else self.by_round(case, parent)), how

    @staticmethod
    def shape(case: dict) -> list:
        """What the measured key moments of a round depend on."""
        return [case["speed"], *((call["size"], call["data"], call["place"]) for call in case["calls"])]

    def planned(self, case: dict) -> dict:
        """A case that has not run, with one call placed by the computed key
        moments: every request begins with its call, and a call takes as long
        as the last call of its name did."""
        calls, t = [], 0.0
        for call in case["calls"]:
            calls.append((t + call["gap"], t + call["gap"] + self.lengths.get(call["call"], 0)))
            t = calls[-1][1]
        begins = {n: calls[n][0] for n, call in enumerate(case["calls"]) if self.form.calls[call["call"]] == "start"}
        return aim(self.rng, case, calls, [expected(self.form, case, begins, k) for k in range(len(case["calls"]))]) or case

    def by_round(self, case: dict, parent: tuple) -> dict:
        """A case with one call placed by the round of its parent: by the key
        moments of that round if it is the parent's case, else by the computed
        ones, from where each request began there."""
        saved, record, seen = parent
        if record["calls"] is None or len(record["calls"]) < len(case["calls"]):
            return case
        count = range(len(case["calls"]))
        if case == saved:
            targets = [marks(seen, self.form, case["speed"], k) for k in count]
        else:
            begins = {i: begin if abs(begin) < INF else seen.calls[i].begin for i, (begin, _) in moments(seen).items()}
            targets = [expected(self.form, case, begins, k) for k in count]
        aimed = aim(self.rng, case, [(c["begin"], c["end"]) for c in record["calls"]], targets)
        return aimed or (retime(self.rng, self.form, case) if case == saved else case)

    def seen(self, case: dict, record: dict, seen: oracle.Round, broken=()) -> int:
        """Take in the round of a case and what the oracle found in it. Returns
        how many state combinations and sets of broken promises it is the first
        to show."""
        self.lengths.update({call["call"]: call["end"] - call["begin"] for call in record["calls"]})
        if not self.kept:
            return 0
        new = (combinations(record, seen) | ({tuple(broken)} if broken else set())) - set(self.saved)
        self.saved.update(dict.fromkeys(new, (case, record, seen)))
        return len(new)
