"""Tests of the oracle, the heuristic and the test cases on constructed rounds."""

import random

import pytest

from host.contracts import CONTRACTS
from host.method import (Call, Contract, Note, Search, Start, Stop, judge, new_case, order, outcome,
                         took)

CLOCK = 100
"""Cycles per clock: a byte takes 1000 on the UART and 800 on the SPI bus."""
UART, HAL = CONTRACTS["zephyr-uart-tx"], CONTRACTS["hal-uart-tx"]
QUIET = Contract(calls=(Start(), Stop(reports="return")), whole="C", cut="", capacity=1,
                 clocks=(0, 10), speeds=(1,))
THREE = Contract(calls=(Start(full=1), Stop()), whole="C", cut="A", capacity=3, clocks=(44, 8), speeds=(1,))
OPEN = Contract(calls=(Start(), Stop(idle=0, reports=None)), whole="C", cut="A", capacity=1, clocks=(0, 10), speeds=(1,))
"""The documentation does not say how a stop reports, and lets it succeed with nothing open."""

TX8 = (0, 8, 0, 50, 0)  # call, size, in, out, return value
TX4 = (0, 4, 4000, 4050, 0)
STOP = (1, 0, 3000, 3090, 0)


def run(contract, calls, notes):
    return judge(contract, [Call(i, *call) for i, call in enumerate(calls)],
                 [Note(*note) for note in notes], CLOCK)


def c(t, owner=None, amount=None):
    return "C", owner, amount, t


def a(t, owner=None):
    return "A", owner, None, t


@pytest.mark.parametrize("contract, calls, notes", [
    (HAL, [TX8], [c(8100)]),
    (HAL, [STOP], [a(3050)]),                                              # nothing to stop
    (HAL, [TX8, STOP], [a(3050)]),
    (HAL, [TX8, STOP, TX4], [a(3050), c(8050)]),
    (HAL, [TX8, (0, 4, 3000, 3050, 2)], [c(8100)]),                        # busy
    (HAL, [TX8, (1, 0, 7900, 8300, 0)], [c(8100), a(8200)]),               # complete during the stop
    (HAL, [(1, 0, 0, 90, 0), (1, 0, 100, 190, 0)], [a(150), a(250)]),
    (HAL, [(1, 0, 0, 90, 1)], []),                                         # a refused stop reports nothing
    (UART, [TX8, STOP], [("X", 0, 3, 3050)]),
    (UART, [TX8, (0, 4, 3000, 3050, -16)], [("D", 0, 8, 8100)]),
    (UART, [(1, 0, 0, 90, -14)], []),
    (QUIET, [TX8, STOP, TX4], [c(8050)]),
    (QUIET, [TX8, (1, 0, 7900, 8300, 0), (0, 4, 9000, 9050, 0)], [c(8100), c(13050)]),
    (QUIET, [STOP], []),
    (THREE, [(0, 8, 100 * i, 100 * i + 50, 0) for i in range(3)], [c(10900 * (i + 1), i) for i in range(3)]),
    (THREE, [(0, 8, 100 * i, 100 * i + 50, i // 3) for i in range(4)], [c(10900 * (i + 1), i) for i in range(3)]),
    (THREE, [(0, 8, 0, 50, 0), (0, 8, 100, 150, 0), STOP], [a(3050, 1), c(10900, 0)]),  # the first one was too far
    (THREE, [STOP], []),
    (OPEN, [TX8, STOP], [a(3050)]),                                        # a report for the request or the stop
    (OPEN, [TX8, STOP, TX4], [c(8050)]),                                   # the return of the stop is the report
    (OPEN, [STOP], [a(3050)]),
    (OPEN, [STOP], []),
])
def test_kept_promises(contract, calls, notes):
    assert run(contract, calls, notes) == []


@pytest.mark.parametrize("contract, calls, notes, broken", [
    (HAL, [(0, 8, 0, 50, 2)], [], "answer: start refused, had to be accepted"),
    (UART, [TX8, (0, 4, 3000, 3050, 0)], [("D", 0, 8, 8100), ("D", 1, 4, 13000)],
     "answer: start accepted, had to be refused"),
    (UART, [TX8, (0, 4, 3000, 3050, -5)], [("D", 0, 8, 8100)], "answer: start refused with another code"),
    (UART, [TX8, (1, 0, 3000, 3090, -14)], [("D", 0, 8, 8100)], "answer: stop refused, had to be accepted"),
    (UART, [(1, 0, 0, 90, -5)], [], "answer: stop refused with another code"),
    (HAL, [TX8], [], "end: never reported"),
    (HAL, [TX8], [c(8100), c(9000)], "end: reported without an open request"),
    (HAL, [TX8, STOP], [a(3050), c(8100)], "end: reported without an open request"),
    (HAL, [TX8, (1, 0, 7900, 8300, 1)], [c(8100), a(8200)], "end: reported without an open request"),
    (HAL, [STOP], [], "end: stop accepted, never reported"),
    (HAL, [TX8, (1, 0, 7900, 8300, 0)], [c(8100)], "end: stop accepted, never reported"),
    (HAL, [TX8], [c(5000)], "end: reported before it is possible"),
    (UART, [TX8], [("X", 0, 8, 8100)], "end: early without a stop"),
    (UART, [TX8], [("D", 0, 7, 8100)], "end: wrong amount"),
    (UART, [TX8, STOP], [("X", 0, 9, 3050)], "end: wrong amount"),
    (UART, [TX8, STOP], [("X", 0, 3, 3050), ("D", 0, 0, 4000)], "end: reported more than once"),
    (UART, [TX8, (0, 4, 3000, 3050, -16)], [("D", 0, 8, 8100), ("D", 1, 4, 13000)],
     "end: reported for a refused request"),
    (QUIET, [TX8, STOP], [c(3100)], "end: reported without an open request"),
    (QUIET, [TX8, STOP, (0, 4, 4000, 4050, 2)], [], "answer: start refused, had to be accepted"),
    (THREE, [(0, 8, 100 * i, 100 * i + 50, 0) for i in range(4)], [c(10900 * (i + 1), i) for i in range(4)],
     "answer: start accepted, had to be refused"),
    (THREE, [(0, 8, 0, 50, 0)], [c(10000, 0)], "end: reported before it is possible"),
    (THREE, [(0, 8, 0, 50, 0), (0, 8, 100, 150, 0), STOP], [c(10900, 0)], "end: never reported"),
    (THREE, [STOP], [a(3050)], "end: reported without an open request"),
    (OPEN, [TX8, STOP], [a(3050), c(8100)], "end: reported without an open request"),
    (OPEN, [TX8], [], "end: never reported"),
    (OPEN, [(1, 0, 0, 90, 1)], [], "answer: stop refused with another code"),
])
def test_broken_promises(contract, calls, notes, broken):
    assert run(contract, calls, notes) == [broken]


def test_every_round_gets_a_verdict():
    """A broken driver can report anything."""
    rng, flagged = random.Random(5), 0
    contracts = [*CONTRACTS.values(), QUIET, THREE, OPEN]
    for _ in range(5000):
        contract, t, calls = rng.choice(contracts), 0, []
        for _ in range(rng.randint(1, 5)):
            kind = rng.randrange(len(contract.calls))
            t_in = t + rng.randint(0, 9000)
            t = t_in + rng.randint(1, 4000)
            size = rng.randint(1, 8) if isinstance(contract.calls[kind], Start) else 0
            calls.append((kind, size, t_in, t, rng.choice([0, 0, 0, 1, 2, -14, -16, -5])))
        notes = [(rng.choice("DXCAE?"), rng.choice([None, -3, 0, 1, 2, 5, 99]),
                  rng.choice([None, 0, 3, 8, 10**6]), rng.randint(0, t + 20000))
                 for _ in range(rng.randint(0, 6))]
        flagged += bool(run(contract, calls, notes))
    assert 2500 < flagged < 5000


def racy(gap, low=41234, high=41244):
    """A stop during a transfer of 64000 cycles; in [low, high) the driver errs.

    The end of the data moves across the stop there, so the order of events
    changes for good and the stop takes longer inside."""
    late, inside = gap >= high, low <= gap < high
    calls = [Call(0, 0, 64, 0, 50, 0), Call(1, 1, 0, 50 + round(gap), 150 + round(gap) + 40 * inside, 0)]
    return outcome(calls, [Note("C", 0, None, 0 if late else 10**6)])


@pytest.mark.parametrize("signs, least, most", [((order, took), 8, 20), ((), 0, 2)])
def test_the_search_narrows_down_to_a_window(signs, least, most):
    """A window of 10 in 80000 cycles that only the order of events leads to; 60 rounds, 20 runs.
    Without the signs it is found by chance only."""
    found = 0
    for seed in range(20):
        search = Search(random.Random(seed), 80000, signs)
        moments = []
        for i in range(60):
            moments.append(search.choose(i))
            search.seen(moments[-1], racy(moments[-1]))
        assert all(0 <= moment <= 80000 for moment in moments)
        found += any(41234 <= moment < 41244 for moment in moments)
    assert least <= found <= most


def test_signs():
    early, inside, late = racy(1000), racy(41240), racy(50000)
    assert (order(early, inside), took(early, inside)) == (0, 40)
    assert (order(inside, late), took(inside, late)) == (1, 40)
    assert (order(early, late), took(early, late)) == (1, 0)


def test_cases_are_random_and_within_the_contract():
    kinds, speeds, sizes, lengths = set(), set(), set(), set()
    small = Contract(calls=(Start(most=8), Stop()), whole="C", cut="A", capacity=None,
                     clocks=(0, 8), speeds=(1, 2))
    for seed in range(500):
        speed, calls = new_case(random.Random(seed), small)
        assert new_case(random.Random(seed), small) == (speed, calls)
        speeds.add(speed)
        lengths.add(len(calls))
        for kind, size in calls:
            kinds.add(kind)
            sizes.add(size if kind == 0 else None)
            assert kind == 0 or size == 0
    assert (kinds, speeds, lengths) == ({0, 1}, {1, 2}, {2, 3, 4})
    assert sizes == {None, *range(1, 9)}
