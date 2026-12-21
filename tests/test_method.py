"""Tests of the oracle, the evidence, the state combinations and the test cases
on constructed rounds."""

import random

import pytest

from host.contracts import CONTRACTS
from host.method import (CALLBACK, CALLS_MAX, CALLS_MIN, IN_CALLBACK, INF, MAIN, MASKED, SEEDS, Call, Case, Contract, Entry, Fuzzer, Note, Query, Round, Sent,
                         Start, Stop, Transfer, aim, by_model, by_reports, by_wire, cell, change, combinations, expected,
                         first_cases, judge, marks, new_case, orders, retime, sequence, timed)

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


def model(facts):
    return by_model(facts, CLOCK)


class Line:
    """Evidence from the line: its data units in the order of time."""

    def __init__(self, sent):
        self.sent = sorted(sent, key=lambda unit: unit.begin)

    def __call__(self, facts):
        return by_wire(facts, self.sent)


def line(*requests, margin=15):
    """A request is (call, units, cycle of its first unit); every unit takes 1000 cycles."""
    return Line(Sent(begin + 1000 * n, begin + 1000 * (n + 1), margin, i, n)
                for i, count, begin in requests for n in range(count))


def units(text, margin=15):
    """Single data units of 1000 cycles: `0.2@2040` is the third one of call 0, `-@5000` one of no request."""
    words = [word.split("@") for word in text.split()]
    return Line(Sent(int(begin), int(begin) + 1000, margin, *((None, None) if name == "-" else map(int, name.split("."))))
                for name, begin in words)


def run(contract, calls, notes, evidence=model):
    return judge(contract, [Call(i, *call) for i, call in enumerate(calls)], [Note(*note) for note in notes], evidence,
                 getattr(evidence, "sent", None))


def facts_of(contract, calls, notes):
    return Round(contract, [Call(i, *call) for i, call in enumerate(calls)], [Note(*note) for note in notes])


def c(t, owner=None, amount=None):
    return "C", owner, amount, t


def a(t, owner=None):
    return "A", owner, None, t


def d(t, owner=0, amount=8):
    return "D", owner, amount, t


# ---- the oracle with the computed duration as evidence ----------------------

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
    (UART, [TX8, (0, 4, 3000, 3050, -16)], [d(8100)]),
    (UART, [TX8, STOP, (0, 4, 3200, 3250, 0)], [("X", 0, 3, 3050), d(7300, 2, 4)]),   # a stop ends the request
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
    (HAL, [(0, 8, 0, 50, 2)], [], "said: start refused, had to be accepted"),
    (UART, [TX8, (0, 4, 3000, 3050, 0)], [d(8100), d(13000, 1, 4)], "said: start accepted, had to be refused"),
    (UART, [TX8, (0, 4, 3000, 3050, -5)], [d(8100)], "said: start refused with another code"),
    (UART, [TX8, (1, 0, 3000, 3090, -14)], [d(8100)], "said: stop refused, had to be accepted"),
    (UART, [(1, 0, 0, 90, -5)], [], "said: stop refused with another code"),
    (HAL, [TX8], [], "end: never reported"),
    (HAL, [TX8], [c(8100), c(9000)], "end: reported without an open request"),
    (HAL, [TX8, STOP], [a(3050), c(8100)], "end: reported without an open request"),
    (HAL, [TX8, (1, 0, 7900, 8300, 1)], [c(8100), a(8200)], "end: reported without an open request"),
    (HAL, [STOP], [], "end: stop accepted, never reported"),
    (HAL, [TX8, (1, 0, 7900, 8300, 0)], [c(8100)], "end: stop accepted, never reported"),
    (HAL, [TX8], [c(5000)], "said: complete, before all data was transferred"),
    (UART, [TX8, STOP], [d(3050)], "said: complete, before all data was transferred"),
    (UART, [TX8], [("X", 0, 8, 8100)], "said: ended early, but nothing stopped it"),
    (UART, [TX8], [d(8100, 0, 7)], "said: wrong amount"),
    (UART, [TX8, STOP], [("X", 0, 9, 3050)], "said: wrong amount"),
    (UART, [TX8, STOP], [("X", 0, 3, 3050), d(4000, 0, 0)], "end: reported more than once"),
    (UART, [TX8, (0, 4, 3000, 3050, -16)], [d(8100), d(13000, 1, 4)], "end: reported for a refused request"),
    (QUIET, [TX8, STOP], [c(3100)], "end: reported without an open request"),
    (QUIET, [TX8, STOP, (0, 4, 4000, 4050, 2)], [], "said: start refused, had to be accepted"),
    (THREE, [(0, 8, 100 * i, 100 * i + 50, 0) for i in range(4)], [c(10900 * (i + 1), i) for i in range(4)],
     "said: start accepted, had to be refused"),
    (THREE, [(0, 8, 0, 50, 0)], [c(10000, 0)], "said: complete, before all data was transferred"),
    (THREE, [(0, 8, 0, 50, 0), (0, 8, 100, 150, 0), STOP], [c(10900, 0)], "end: never reported"),
    (THREE, [STOP], [a(3050)], "end: reported without an open request"),
    (OPEN, [TX8, STOP], [a(3050), c(8100)], "end: reported without an open request"),
    (OPEN, [TX8], [], "end: never reported"),
    (OPEN, [(1, 0, 0, 90, 1)], [], "said: stop refused with another code"),
])
def test_broken_promises(contract, calls, notes, broken):
    assert run(contract, calls, notes) == [broken]


def test_every_round_gets_a_verdict():
    """A broken driver can report anything, and so can a broken line."""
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
        seen = line(*((rng.randrange(6), rng.randint(0, 9), rng.randint(0, t)) for _ in range(rng.randint(0, 3))))
        flagged += all(run(contract, calls, notes, evidence) for evidence in (model, by_reports, seen))
    assert 2500 < flagged < 5000


# ---- the same rounds with three sources of evidence -------------------------

TX_B = (0, 4, 8100, 8150, 0)
"""A second request, accepted 60 cycles after the line is done with the first."""


@pytest.mark.parametrize("calls, notes, evidence, broken", [
    # The driver takes B after the line is done and before it reports the end of A.
    ([TX8, TX_B], [d(9000), d(13000, 1, 4)], line((0, 8, 40), (1, 4, 8140)), []),
    ([TX8, TX_B], [d(9000), d(13000, 1, 4)], model, []),
    ([TX8, TX_B], [d(9000), d(13000, 1, 4)], by_reports, ["said: start accepted, had to be refused"]),
    # The driver reports the end of A and takes B while the last two units of A are on the line.
    ([TX8, (0, 4, 6300, 6350, 0)], [d(6200), d(13000, 1, 4)], line((0, 8, 40), (1, 4, 8040)),
     ["line: data after the end of its request was told", "said: complete, before all data was transferred",
      "said: start accepted, had to be refused"]),
    ([TX8, (0, 4, 6300, 6350, 0)], [d(6200), d(13000, 1, 4)], by_reports, []),
    # The line starts 2000 cycles after the call; the driver takes B while the last unit of A is on it.
    ([TX8, (0, 4, 9500, 9550, 0)], [d(10200), d(14200, 1, 4)], line((0, 8, 2000), (1, 4, 10000)),
     ["said: start accepted, had to be refused"]),
    ([TX8, (0, 4, 9500, 9550, 0)], [d(10200), d(14200, 1, 4)], model, []),
    # A call across the end of A on the line: both answers fit.
    ([TX8, (0, 4, 8000, 8050, 0)], [d(8100), d(13000, 1, 4)], line((0, 8, 40), (1, 4, 8040)), []),
    ([TX8, (0, 4, 8000, 8050, -16)], [d(8100)], line((0, 8, 40)), []),
    # The line is done and the driver has said so: it has to take the next request.
    ([TX8, (0, 4, 8300, 8350, -16)], [d(8200)], line((0, 8, 40)), ["said: start refused, had to be accepted"]),
    ([TX8, (0, 4, 8100, 8150, -16)], [d(8200)], line((0, 8, 40)), []),         # not yet said
    # What the driver reports about the data is checked against the line.
    ([TX8], [d(8100)], line((0, 7, 40)), ["line: data missing", "said: complete, before all data was transferred"]),
    ([TX8], [d(8100)], line(), ["line: data missing", "said: complete, before all data was transferred"]),
    ([TX8, (0, 4, 3000, 3050, -16)], [d(8100)], line((0, 8, 40), (1, 4, 8040)),
     ["line: data of a refused request"]),
    # After an accepted stop the unit that is on the line may run out; the next request is welcome.
    ([TX8, STOP, (0, 4, 3200, 3250, 0)], [("X", 0, 4, 3050), d(8100, 2, 4)], line((0, 4, 40), (2, 4, 4040)), []),
    ([TX8, STOP, (0, 4, 3200, 3250, -16)], [("X", 0, 4, 3050)], line((0, 4, 40)),
     ["said: start refused, had to be accepted"]),
    ([TX8, (1, 0, 3000, 3090, -14)], [d(8100)], line((0, 8, 40)), ["said: stop refused, had to be accepted"]),
])
def test_the_verdict_depends_on_the_evidence(calls, notes, evidence, broken):
    assert run(UART, calls, notes, evidence) == broken


# ---- the line: the data of the accepted requests and nothing else ------------

CUT = ("X", 0, None, 3050)
"""The driver tells that the stop has ended the first request; it names no amount."""


@pytest.mark.parametrize("calls, notes, text, broken", [
    # A stop leaves the first units. The one that has begun may run out or be cut.
    ([TX8, STOP], [CUT], "0.0@40 0.1@1040 0.2@2040 0.3@3040", []),
    ([TX8, STOP], [CUT], "0.0@40 0.1@1040 0.2@2040 -@3040", []),
    ([TX8, STOP], [CUT], "", []),                                          # it came before the first unit
    # No other unit begins once the end is told, right after it or with the next request.
    ([TX8, STOP], [CUT], "0.0@40 0.1@1040 0.2@2040 0.3@3040 0.4@4040", ["line: data after the end of its request was told"]),
    ([TX8, STOP, (0, 1, 9000, 9050, 0)], [CUT, d(11200, 2, 1)], "0.0@40 0.1@1040 0.2@2040 0.3@9040 2.0@10040",
     ["line: data after the end of its request was told"]),
    ([TX8], [d(8100)], "0.0@40 0.1@1040 0.2@2040 0.3@3040 0.4@4040 0.5@5040 0.6@6040 0.7@7040 0.7@9040",
     ["line: data after the end of its request was told", "line: data repeated", "said: complete, before all data was transferred"]),
    # Nothing is missing, wrong, repeated or out of order.
    ([TX4], [d(8100, 0, 4)], "0.0@4040 0.1@5040 0.3@6040", ["line: data missing", "said: complete, before all data was transferred"]),
    ([TX8, STOP], [CUT], "0.0@40 0.2@1040", ["line: data missing"]),
    ([TX4], [d(8100, 0, 4)], "0.0@4040 0.1@5040 -@6040 0.3@7040",
     ["line: data missing", "line: data of no request", "said: complete, before all data was transferred"]),
    ([TX4], [d(9100, 0, 4)], "0.0@4040 0.1@5040 0.1@6040 0.2@7040 0.3@8040", ["line: data repeated"]),
    ([TX4], [d(8100, 0, 4)], "0.0@4040 0.2@5040 0.1@6040 0.3@7040", ["line: data out of order"]),
    ([TX4], [d(8100, 0, 4)], "0.0@4040 0.1@5040 0.2@6040 0.3@7040 -@9000", ["line: data of no request"]),
    # What the next request does to the rest of the stopped one is not explained by the stop.
    ([TX8, STOP, (0, 2, 4500, 4550, 0)], [CUT, d(6600, 2, 2)], "0.0@40 0.1@1040 0.2@2040 0.3@3040 -@4040 2.1@5560",
     ["line: data missing", "line: data of no request", "said: complete, before all data was transferred"]),
])
def test_the_line_shows_the_data_of_the_accepted_requests_and_nothing_else(calls, notes, text, broken):
    assert run(UART, calls, notes, units(text)) == broken


def test_the_data_of_one_request_comes_in_one_piece():
    both = [(0, 2, 0, 50, 0), (0, 2, 100, 150, 0)]
    told = [c(4400, 0), c(4500, 1)]
    assert run(THREE, both, told, units("1.0@300 1.1@1300 0.0@2300 0.1@3300")) == []       # in any order of the requests
    assert run(THREE, both, told, units("0.0@300 1.0@1300 0.1@2300 1.1@3300")) == ["line: data of two requests mixed"]


@pytest.mark.parametrize("amount, text, broken", [
    (4, "0.0@40 0.1@1040 0.2@2040 0.3@3040", []),
    (3, "0.0@40 0.1@1040 0.2@2040 0.3@3040", ["said: wrong amount"]),      # the line shows one unit more
    (5, "0.0@40 0.1@1040 0.2@2040 0.3@3040", ["said: wrong amount"]),
    (3, "0.0@40 0.1@1040 0.2@2040 -@3040", []),                            # the unit that the stop has cut
    (4, "0.0@40 0.1@1040 0.2@2040 -@3040", []),                            # can count or not
    (2, "0.0@40 0.1@1040 0.2@2040 -@3040", ["said: wrong amount"]),
])
def test_the_amount_of_a_stopped_request_is_what_the_line_shows(amount, text, broken):
    assert run(UART, [TX8, STOP], [("X", 0, amount, 3050)], units(text)) == broken


def test_a_request_whose_data_is_all_there_cannot_be_ended_early():
    late = [(0, 2, 0, 50, 0), (1, 0, 6200, 6290, 0)]        # the stop comes after the last unit, before the report
    wrong = ["said: ended early, but all data was transferred before the stop"]
    assert run(THREE, late, [a(6250, 0)], line((0, 2, 4000))) == wrong
    assert run(THREE, late, [a(6250, 0)]) == wrong                         # computed: 6000 cycles
    assert run(THREE, late, [a(6250, 0)], by_reports) == []                # the software alone cannot know
    assert run(THREE, late, [a(6250, 0)], line((0, 2, 4250))) == []        # the data ends during the call
    assert run(HAL, [(0, 2, 0, 50, 0), (1, 0, 2100, 2190, 0)], [a(2150)], line((0, 2, 40))) == []   # it speaks of the stop
    assert run(UART, [TX8, (1, 0, 8100, 8190, 0)], [("X", 0, 8, 8150)], line((0, 8, 40))) == []     # it says that all was sent


def test_one_reading_that_explains_the_round_is_enough():
    """The documentation does not say how a stop reports. If no reading fits, the nearest one is told."""
    assert run(OPEN, [TX8, STOP], [], line((0, 3, 40))) == []              # ended by the return of the stop
    assert run(OPEN, [TX8, STOP], [a(5100)], line((0, 5, 40))) == []       # ended by the report
    assert run(OPEN, [TX8, STOP], [], line((0, 5, 40))) == ["line: data after the end of its request was told"]


# ---- calls inside another call: either can have taken effect first ----------

def nested(*calls):
    """Calls as (kind, size, in, out, return value); one whose times lie inside another was made in a callback."""
    return [Call(i, *call) for i, call in enumerate(calls)]


def spans(contract, calls, notes=()):
    return [[(c.i, c.t_in, c.t_out) for c in order] for order in orders(contract, calls, [Note(*note) for note in notes])]


def test_the_orders_of_calls_inside_each_other():
    apart = nested((0, 8, 0, 50, 0), (1, 0, 100, 190, 0))
    assert spans(HAL, apart) == [[(0, 0, 50), (1, 100, 190)]]
    inside = nested((0, 8, 0, 500, 0), (0, 4, 100, 200, 0), (1, 0, 300, 400, 0))
    assert spans(HAL, inside) == [[(0, 0, 100), (1, 100, 200), (2, 300, 400)], [(1, 100, 200), (0, 200, 300), (2, 300, 400)],
                                  [(1, 100, 200), (2, 300, 400), (0, 400, 500)]]
    deep = nested((0, 8, 0, 900, 0), (0, 4, 100, 800, 0), (1, 0, 300, 400, 0))
    assert len(spans(HAL, deep)) == 4 and [(2, 300, 400), (1, 400, 800), (0, 800, 900)] in spans(HAL, deep)
    # The callback in which the second call was made had told the end of the stop: the stop came first.
    stop = nested((1, 0, 0, 500, 0), (0, 4, 100, 200, 0))
    assert len(spans(HAL, stop, [c(90)])) == 2 and spans(HAL, stop, [a(90)]) == [[(0, 0, 100), (1, 100, 200)]]


def test_a_round_is_wrong_only_if_no_order_of_the_calls_explains_it():
    def verdict(calls, notes, evidence):
        return judge(UART, nested(*calls), [Note(*note) for note in notes], evidence, evidence.sent)

    # The end of the first request comes while the second is being started, and its callback starts a third.
    calls = [TX8, (0, 4, 8000, 8500, 0), (0, 2, 8200, 8300, -16)]
    sent = line((0, 8, 40), (1, 4, 8250))
    assert verdict(calls, [d(8150), d(12400, 1, 4)], sent) == []           # the second came first
    calls = [TX8, (0, 4, 8000, 8500, -16), (0, 2, 8200, 8300, 0)]
    sent = line((0, 8, 40), (2, 2, 8250))
    assert verdict(calls, [d(8150), d(10400, 2, 2)], sent) == []           # the third came first
    calls = [TX8, (0, 4, 8000, 8500, 0), (0, 2, 8200, 8300, 0)]
    sent = line((0, 8, 40), (1, 4, 8250), (2, 2, 12250))
    assert verdict(calls, [d(8150), d(12400, 1, 4), d(14400, 2, 2)], sent) == ["said: start accepted, had to be refused"]
    # A request is started in the callback that tells the end of a stop. The stop cannot have ended it.
    calls = [TX8, (1, 0, 3000, 3500, 0), (0, 2, 3100, 3200, 0)]
    sent = units("0.0@40 0.1@1040 0.2@2040 0.3@3040 2.0@4040")
    assert verdict(calls, [("X", 0, 4, 3060), d(6100, 2, 2)], sent) == ["line: data missing", "said: complete, before all data was transferred"]


def test_a_call_that_the_adapter_has_not_made_says_nothing():
    assert run(HAL, [(0, 8, 0, 50, -1000)], []) == [] and run(HAL, [(0, 8, 0, 50, 2)], []) != []
    assert run(UART, [(1, 0, 0, 90, -1000)], []) == [] and run(UART, [(1, 0, 0, 90, -5)], []) != []


def test_what_a_query_answers_has_to_be_true_for_the_device():
    """Query 2 answers 1 for busy and 0 for idle. The data of the request is on the line from 40 to 8040, its end is told at 8150."""
    asks = Contract(calls=(*UART.calls, Query(busy=1, idle=0)), whole="D", cut="X", capacity=1, clocks=(0, 10), speeds=(1,))
    sent = line((0, 8, 40))

    def verdict(*queries, notes=((d(8150)),), calls=(TX8,)):
        return run(asks, [*calls, *((2, 0, t_in, t_in + 50, rc) for t_in, rc in queries)], list(notes), sent)

    assert verdict((2000, 1), (8060, 1), (8060, 0), (8200, 0)) == []        # between the end and its report both answers fit
    assert verdict((2000, 0)) == ["said: idle, but a request is in work"]
    assert verdict((8200, 1)) == ["said: busy, but no request is in work"]
    assert verdict((8010, 0)) == []                                         # the data ends during the call
    assert verdict((2000, 7), (9000, 7)) == []                              # an answer that the documentation leaves open
    stopped = units("0.0@40 0.1@1040 0.2@2040 0.3@3040")                    # a stop at 3000; the last unit still runs out
    for rc in (0, 1):
        assert run(asks, [TX8, STOP, (2, 0, 3500, 3550, rc)], [("X", 0, 4, 3060)], stopped) == []
    assert run(asks, [TX8, STOP, (2, 0, 4500, 4550, 1)], [("X", 0, 4, 3060)], stopped) == ["said: busy, but no request is in work"]
    unknown = Contract(**{**asks.__dict__, "calls": (*UART.calls, Query())})
    assert run(unknown, [TX8, (2, 0, 2000, 2050, 0)], [d(8150)], sent) == []


def test_what_each_source_knows():
    facts = facts_of(UART, [TX8, (0, 4, 9000, 9050, 0), (1, 0, 9500, 9590, 0)],
                     [d(8100), ("X", 1, 1, 9550)])
    assert by_reports(facts) == {0: Transfer(-INF, 8100, 8100, 8100, -INF), 1: Transfer(-INF, 9550, 9550, 9550, -INF)}
    computed = by_model(facts, CLOCK)
    assert computed[0] == Transfer(0, 8000, 7960, 8090, 7960)              # half a cycle for each of its 80 clocks
    assert computed[1] == Transfer(9000, 10000, 12980, 13070, 12980)       # the stop at 9500 lets one unit complete
    measured = by_wire(facts, [*(Sent(40 + 1000 * n, 1040 + 1000 * n, 15 + 10 * n, 0, n) for n in range(8)),
                               Sent(9040, 10040, 15, 1, 0)])
    assert measured[0] == Transfer(40, 8040, 7955, 8125, 7955)             # the margin is that of the last unit
    assert measured[1] == Transfer(9040, 10040, 10025, 10055, INF)         # one unit of four
    assert by_wire(facts, [])[0] == Transfer(INF, INF, -INF, -INF, INF)    # accepted, nothing on the line
    assert by_reports(facts_of(UART, [TX8], []))[0].lo == INF               # never reported


# ---- state coverage ---------------------------------------------------------

def test_a_cell_says_what_the_device_does_and_what_the_driver_has_told():
    moving = Transfer(100, 8100, 0, 0, 0)
    silent = facts_of(UART, [TX8], [])
    assert [cell(silent, moving, 0, t) for t in (0, 99, 100, 8099, 8100, 9000)] == [1, 1, 4, 4, 7, 7]
    done = facts_of(UART, [TX8], [d(5000)])
    assert [cell(done, moving, 0, t) for t in (50, 5000, 5001, 8100)] == [1, 4, 5, 8]
    cut = facts_of(UART, [TX8, STOP], [("X", 0, 3, 3050), d(4000, 0, 0)])
    assert [cell(cut, moving, 0, t) for t in (3000, 3051, 4500, 8100)] == [4, 6, 6, 9]   # the first report counts
    late = Transfer(6000, 8100, 0, 0, 0)
    assert cell(done, late, 0, 5500) == 2 and cell(cut, late, 0, 5500) == 3     # told before the data began
    assert cell(silent, Transfer(INF, INF, -INF, -INF, INF), 0, 10**9) == 1     # nothing on the line
    quiet = facts_of(QUIET, [TX8, STOP], [])
    assert cell(quiet, moving, 0, 3091) == 6                                   # the return of the stop told it


def test_combinations_tell_where_a_call_met_an_earlier_request():
    def seen(t_in, rc=-16):
        facts = facts_of(UART, [TX8, (0, 4, t_in, t_in + 50, rc)], [d(8200)])
        return combinations(facts, line((0, 8, 40))(facts))

    def key(cell_in, cell_out, kind=0, accepted=True, place=MAIN, inside=None):
        return 0, kind, place, inside, accepted, cell_in, cell_out

    assert seen(3000) == seen(7900) == {key(4, 4, accepted=False)}         # the same cell, whatever the distance
    assert seen(3000, 0) == {key(4, 4)}                                    # another answer
    assert seen(8000, 0) == {key(4, 7)}                                    # the data ends during the call
    assert seen(8100, 0) == {key(7, 7)}
    assert seen(8180, 0) == {key(7, 8)}                                    # the driver tells the end during the call
    assert seen(8300, 0) == {key(8, 8)}
    facts = facts_of(UART, [TX8, (0, 4, 8300, 8350, 0)], [d(8200), d(13000, 1, 4)])
    assert combinations(facts, by_reports(facts)) == {key(8, 8)}
    facts = facts_of(UART, [TX8, STOP, (0, 4, 3200, 3250, 0)], [("X", 0, 3, 3050), d(8100, 2, 4)])
    assert combinations(facts, line((0, 4, 40), (2, 4, 4040))(facts)) == {key(4, 6, 1), key(6, 6)}
    refused = facts_of(UART, [TX8, (0, 4, 3000, 3050, -16), (1, 0, 3550, 3640, 0)], [("X", 0, 3, 3600)])
    assert combinations(refused, line((0, 4, 40))(refused)) == {key(4, 4, accepted=False), key(4, 6, 1)}  # a refused call is no request
    inner = Round(UART, [Call(0, *TX8), Call(1, 1, 0, 3000, 3500, 0), Call(2, 0, 4, 3100, 3200, 0, CALLBACK, 1)], [Note("X", 0, 4, 3050)])
    assert combinations(inner, line((0, 4, 40))(inner)) == {key(4, 6, 1), key(6, 6, place=CALLBACK, inside=1)}


# ---- test cases and their mutation ------------------------------------------

SMALL = Contract(calls=(Start(most=8), Stop()), whole="C", cut="A", capacity=None, clocks=(0, 8), speeds=(1, 2))
HZ = 1000


def within(case):
    assert CALLS_MIN <= len(case.steps) <= CALLS_MAX and case.speed in SMALL.speeds and case.steps[0][2:] == (0, 0)
    for kind, size, gap, masked in case.steps:
        assert (1 <= size <= 8 if kind == 0 else kind == 1 and size == 0) and 0 <= gap <= 1.25 * HZ * 64
        assert masked == IN_CALLBACK or 0 <= masked <= gap
    return case


def where(step):
    return CALLBACK if step[3] == IN_CALLBACK else MASKED if step[3] else MAIN


def test_cases_are_random_and_within_the_contract():
    kinds, speeds, sizes, lengths, places = set(), set(), set(), set(), set()
    for seed in range(500):
        case = within(new_case(random.Random(seed), SMALL, HZ))
        assert new_case(random.Random(seed), SMALL, HZ) == case
        speeds.add(case.speed)
        lengths.add(len(case.steps))
        kinds |= {step[0] for step in case.steps}
        sizes |= {step[1] for step in case.steps if step[0] == 0}
        places |= {(step[0], where(step)) for step in case.steps[1:]}
        assert max(step[2] for step in case.steps) <= 1.25 * HZ / case.speed * 8 * max([step[1] for step in case.steps] + [1])
    assert (kinds, speeds, lengths, sizes) == ({0, 1}, {1, 2}, set(range(2, 9)), set(range(1, 9)))
    assert places == {(kind, place) for kind in (0, 1) for place in (MAIN, MASKED, CALLBACK)}


def test_a_call_is_made_only_where_the_table_allows_it():
    some = Contract(calls=SMALL.calls, whole="C", cut="A", capacity=None, clocks=(0, 8), speeds=(1,), places=((MAIN, CALLBACK), (MASKED,)))
    rng, places = random.Random(4), set()
    for _ in range(300):
        case = new_case(rng, some, HZ)
        for changed in (case, change(rng, some, HZ, case), sequence(rng, some, HZ, case)):
            places |= {(step[0], where(step)) for step in changed.steps[1:]}
    assert places == {(0, MAIN), (0, CALLBACK), (1, MASKED)} | places & {(1, MAIN)}     # the first call of a case can become a later one


def test_the_masked_cycles_lie_inside_the_gap():
    assert timed((0, 8, 500, 300), 200) == (0, 8, 200, 200) and timed((0, 8, 500, 300), 900) == (0, 8, 900, 300)
    assert timed((0, 8, 500, 300), 0) == (0, 8, 1, 1)
    assert timed((0, 8, 500, 0), 0) == (0, 8, 0, 0) and timed((0, 8, 500, IN_CALLBACK), 0) == (0, 8, 0, IN_CALLBACK)


def test_the_first_cases_have_the_three_shapes_and_then_random_ones():
    many = Contract(calls=(Start(most=8), Stop(), Start(most=3), Stop()), whole="C", cut="A", capacity=None,
                    clocks=(0, 8), speeds=(1,))
    shapes = set()
    for seed in range(50):
        cases = first_cases(random.Random(seed), many, HZ)
        assert cases == first_cases(random.Random(seed), many, HZ) and len(cases) == SEEDS
        sorts = [[type(many.calls[step[0]]) for step in case.steps] for case in cases]
        assert sorts[:3] == [[Start, Start], [Start, Stop], [Start, Stop, Start]]
        assert all(case.steps[0][2] == 0 and CALLS_MIN <= len(case.steps) <= CALLS_MAX for case in cases)
        assert all(1 <= step[1] <= many.calls[step[0]].most for case in cases for step in case.steps if step[0] in (0, 2))
        assert all(step[3] == 0 for case in cases[:3] for step in case.steps)      # the shapes in the main program
        shapes |= {tuple(step[0] for step in case.steps) for case in cases[:3]}
    assert {(0, 0), (0, 2), (2, 0), (2, 2), (0, 1), (2, 3)} <= shapes     # any call of the sort
    only = Contract(calls=(Start(most=8),), whole="C", cut="", capacity=None, clocks=(0, 8), speeds=(1,))
    cases = first_cases(random.Random(1), only, HZ)                        # no stop: one shape, the others random
    assert len(cases) == SEEDS and len(cases[0].steps) == 2 and len({len(case.steps) for case in cases}) > 3


def test_mutations_change_one_thing_and_stay_within_the_contract():
    rng = random.Random(3)
    for seed in range(300):
        case = new_case(random.Random(seed), SMALL, HZ)
        changed = within(change(rng, SMALL, HZ, case))
        same = [x == y for x, y in zip(case.steps, changed.steps)]
        assert len(changed.steps) == len(case.steps)
        assert (changed.speed != case.speed and all(same)) or (changed.speed == case.speed and same.count(False) <= 1)
        moved = within(retime(rng, SMALL, HZ, case))
        assert moved.speed == case.speed and [(*x[:2], where(x)) for x in moved.steps] == [(*x[:2], where(x)) for x in case.steps]
        assert sum(x[2] != y[2] for x, y in zip(case.steps[1:], moved.steps[1:])) <= 1 and moved.steps[0] == case.steps[0]
        other = within(sequence(rng, SMALL, HZ, case))
        assert other.speed == case.speed and abs(len(other.steps) - len(case.steps)) <= 1
        if len(other.steps) == len(case.steps):
            assert sum(x != y for x, y in zip(case.steps, other.steps)) <= 1


STOPPED = [TX8, (0, 4, 3000, 3050, -16), (1, 0, 3550, 3640, 0), (0, 8, 99000, 99050, 0)]
"""A request, a refused one, a stop that ends the first after four of its units, and one more long after."""


def test_key_moments_are_those_that_the_moved_call_does_not_move():
    facts = facts_of(UART, STOPPED, [("X", 0, 3, 3600), d(107100, 3)])
    known = line((0, 4, 40), (3, 8, 99040))(facts)
    assert marks(facts, known, CLOCK, 0) == []
    assert marks(facts, known, CLOCK, 1) == marks(facts, known, CLOCK, 2) == [40, 8040]    # as if nothing stopped it
    assert marks(facts, known, CLOCK, 3) == [40, 4040, 3600]                # after the stop: what was measured
    assert marks(facts, by_model(facts, CLOCK), CLOCK, 3) == [0, 4000, 3600]
    silent = facts_of(UART, [TX8, TX4], [])
    assert marks(silent, line()(silent), CLOCK, 1) == []                    # nothing on the line, nothing told
    early = facts_of(UART, [TX8, (1, 0, 60, 150, 0), (0, 8, 99000, 99050, 0)], [("X", 0, 0, 100), d(107100, 2)])
    known = line((2, 8, 99040))(early)                      # stopped before its data began: no begin and no end
    assert marks(early, known, CLOCK, 1) == [] and marks(early, known, CLOCK, 2) == [100]
    assert combinations(early, known) == {(0, 1, MAIN, None, True, 1, 3), (0, 0, MAIN, None, True, 3, 3)}


def test_expected_moments_come_from_the_begin_and_the_computed_time():
    case = Case(1, ((0, 8, 0, 0), (0, 4, 500, 0), (1, 0, 700, 0)))
    assert [expected(UART, CLOCK, case, {0: 40, 1: 9000}, k) for k in range(3)] == [[], [40, 8040], [40, 8040, 9000, 13000]]
    assert expected(UART, 2 * CLOCK, case, {0: 40}, 2) == [40, 16040]


def test_aim_moves_one_call_next_to_a_key_moment():
    case = Case(1, ((0, 8, 0, 0), (0, 4, 2950, 0), (1, 0, 500, 0)))
    calls = [(0, 50), (3000, 3050), (3550, 3640)]
    moments = [[], [40, 8040], [40, 8040, 3600]]
    rng, entries = random.Random(1), {1: set(), 2: set()}
    for _ in range(600):
        aimed = aim(rng, case, calls, moments)
        moved = [n for n in range(3) if aimed.steps[n] != case.steps[n]]
        assert len(moved) <= 1 and aimed.steps[0] == case.steps[0]
        for n in moved:
            entries[n].add(calls[n][0] + aimed.steps[n][2] - case.steps[n][2])
    for n, length in ((1, 50), (2, 90)):                     # from one length before the call to one length after it
        assert all(any(mark - 2 * length <= entry <= mark + length for mark in moments[n]) or entry == calls[n - 1][1]
                   for entry in entries[n])
        assert all(any(abs(entry - mark) <= 2 * length for entry in entries[n]) for mark in moments[n][1:])
    assert aim(rng, case, calls, [[], [], []]) is None
    assert aim(rng, case, [(0, 0), (2950, 2950), (3450, 3450)], [[], [8000], []]).steps[1] == (0, 4, 8000, 0)    # no length


# ---- the fuzzer -------------------------------------------------------------

def show(fuzzer, t_in, rc=-16):
    """Give the fuzzer a round in which a second request meets the first at `t_in`."""
    case, how = fuzzer.next()
    facts = facts_of(UART, [TX8, (0, 4, t_in, t_in + 50, rc)], [d(8200)])
    return how, fuzzer.seen(case, facts, line((0, 8, 40))(facts))


def test_the_fuzzer_saves_the_first_case_of_each_state_combination():
    fuzzer = Fuzzer(random.Random(2), UART, 80_000_000, aimed=False)
    assert [show(fuzzer, 3000) for _ in range(SEEDS)] == [("new", 1)] + [("new", 0)] * (SEEDS - 1)
    met = (0, 0, MAIN, None, False, 4, 4)
    saved = fuzzer.saved[met]
    assert saved.case == fuzzer.first[0]
    how, new = show(fuzzer, 7900)                           # nearer to the end, but the same combination
    assert how in ("time", "change", "sequence") and new == 0 and fuzzer.saved[met] is saved
    assert show(fuzzer, 8000, 0)[1] == 1 and len(fuzzer.saved) == 2
    assert {show(fuzzer, 3000)[0] for _ in range(60)} == {"time", "change", "sequence"}
    facts = facts_of(UART, [TX8, (0, 4, 3000, 3050, -16)], [d(8200)])          # the same state, and something wrong
    assert [fuzzer.seen(saved.case, facts, line((0, 8, 40))(facts), bad) for bad in (("a",), ("a",), ("a", "b"), ())] == [1, 0, 1, 0]
    assert fuzzer.saved["a", "b"].case == saved.case
    without = Fuzzer(random.Random(2), UART, 80_000_000, kept=False, aimed=False)
    assert {show(without, 3000) for _ in range(30)} == {("new", 0)} and without.saved == {}


def test_fuzzers_with_the_same_seed_begin_with_the_same_cases():
    made = [Fuzzer(random.Random("cases 1"), UART, 80_000_000, kept, aimed)
            for kept, aimed in ((True, True), (True, False), (False, True), (False, False))]
    for fuzzer in made:
        assert [fuzzer.next() for _ in range(SEEDS)] == [(case, "new") for case in made[0].first]
    assert made[1].next() == made[3].next() != made[2].next()      # nothing saved: random, or placed by theory


def test_without_saved_cases_a_call_is_placed_by_what_theory_expects():
    """A call takes as long as the last call of its kind; a request begins with its call."""
    for seed in range(40):
        plain, fuzzer = (Fuzzer(random.Random(seed), UART, 80_000_000, kept=False, aimed=aimed) for aimed in (False, True))
        for _ in range(SEEDS):
            assert fuzzer.next() == plain.next()
        facts = facts_of(UART, [TX8, STOP], [("X", 0, 3, 3050)])            # a start took 50 cycles, a stop 90
        assert fuzzer.seen(fuzzer.first[0], facts, by_model(facts, CLOCK)) == 0 and fuzzer.lengths == {0: 50, 1: 90}
        (random_case, _), (case, how) = plain.next(), fuzzer.next()
        moved = [n for n, (x, y) in enumerate(zip(random_case.steps, case.steps)) if x != y]
        assert how == "new" and case.speed == random_case.speed and len(case.steps) == len(random_case.steps)
        assert len(moved) <= any(step[0] == 0 for step in random_case.steps[:-1])
        entries, t = [], 0
        for kind, _, gap, _ in case.steps:
            entries.append(t + gap)
            t += gap + (50, 90)[kind]
        clock = 80_000_000 / case.speed
        for k in moved:                                     # next to the begin or the computed end of an earlier request
            length = (50, 90)[case.steps[k][0]]
            moments = [m for n, (kind, size, _, _) in enumerate(case.steps[:k]) if kind == 0
                       for m in (entries[n], entries[n] + clock * 10 * size)]
            assert case.steps[k][2] <= 1 or any(m - 2 * length - 1 <= entries[k] <= m + length + 1 for m in moments)


def test_a_call_is_placed_by_the_round_of_the_saved_case():
    fuzzer = Fuzzer(random.Random(6), UART, 100)            # 100 cycles per clock at speed 1
    case = Case(1, ((0, 8, 0, 0), (0, 4, 2950, 0)))
    facts = facts_of(UART, [TX8, (0, 4, 3000, 3050, -16), (0, 8, 99000, 99050, 0)], [d(8200), d(107100, 2)])
    parent = Entry(case, facts, line((0, 8, 40), (2, 8, 99040))(facts))
    entries = {3000 + fuzzer.placed(case, parent).steps[1][2] - 2950 for _ in range(300)}
    assert all(any(mark - 100 <= entry <= mark + 50 for mark in (40, 8040, 8200)) or entry == 50 for entry in entries)
    assert min(entries) == 50 and max(entries) > 8100       # the begin lies before the call can come
    longer = Case(1, ((0, 16, 0, 0), (0, 4, 2950, 0)))      # another size: the end is expected, not measured
    entries = {3000 + fuzzer.placed(longer, parent).steps[1][2] - 2950 for _ in range(300)}
    assert all(any(mark - 100 <= entry <= mark + 50 for mark in (40, 16040)) or entry == 50 for entry in entries)
    assert max(entries) > 15900 and fuzzer.placed(longer, parent).steps[0] == (0, 16, 0, 0)
    alone = Entry(case, facts_of(UART, [(0, 8, 0, 50, -16), TX4], []), {})
    assert fuzzer.placed(case, alone).steps[0] == case.steps[0]              # no key moment: a random time


# ---- drivers that tell an end in two steps -----------------------------------

TWO = Contract(calls=(Start(full=-16), Stop(idle=-1, reports="return")), whole="", cut="", capacity=1,
               clocks=(0, 10), speeds=(1,), taken="B", flushed="C")
"""B: the driver has taken all data of a request. C: the device has transferred everything."""


def b(t):
    return ("B", None, None, t)


def flushed(t):
    return ("C", None, None, t)


SENT8 = line((0, 8, 50))  # the 8 units of the first request: 50 to 8050


@pytest.mark.parametrize("calls, notes, evidence, broken", [
    # taken while the data still moves, and the line told free when it is
    ([TX8], [b(6100), flushed(8100)], SENT8, []),
    # a request after "taken" is accepted although the line still moves: the driver may
    ([TX8, (0, 4, 6500, 6550, 0)], [b(6100), b(10100), flushed(12100)], line((0, 8, 50), (1, 4, 8050)), []),
    # and has to be accepted
    ([TX8, (0, 4, 6500, 6550, -16)], [b(6100), flushed(8100)], SENT8, ["said: start refused, had to be accepted"]),
    # before "taken" the device is full
    ([TX8, (0, 4, 3000, 3050, 0)], [b(6100), b(10100), flushed(12100)], line((0, 8, 50), (1, 4, 8050)),
     ["said: start accepted, had to be refused"]),
    # "taken" comes during a call: both answers fit, for a stop and for a start
    ([TX8, (1, 0, 6000, 6200, -1)], [b(6100), flushed(8100)], SENT8, []),
    ([TX8, (1, 0, 6000, 6200, 0)], [flushed(8100)], line((0, 7, 50)), ["end: flushed reported with nothing sent"]),
    ([TX8, (0, 4, 6000, 6200, -16)], [b(6100), flushed(8100)], SENT8, []),
    ([TX8, (1, 0, 5000, 5200, -1)], [b(6100), flushed(8100)], SENT8, ["said: stop refused, had to be accepted"]),
    # the line is told free while it still moves
    ([TX8], [b(6100), flushed(7000)], SENT8, ["said: flushed, before all data was transferred"]),
    # data that the driver took never reaches the line
    ([TX8], [b(6100), flushed(8100)], line((0, 6, 50)),
     ["line: data missing", "said: flushed, before all data was transferred"]),
    # the line is told free twice
    ([TX8], [b(6100), flushed(8100), flushed(9000)], SENT8, ["end: flushed reported with nothing sent"]),
    # a stop that reports by its return leaves nothing to tell
    ([TX8, STOP], [flushed(5100)], line((0, 3, 50)), ["end: flushed reported with nothing sent"]),
    ([TX8, STOP], [], line((0, 3, 50)), []),
    # the line is never told free
    ([TX8], [b(6100)], SENT8, ["end: flushed never reported"]),
    # the software alone cannot tell that the line still moves
    ([TX8], [b(6100), flushed(7000)], by_reports, []),
])
def test_an_end_in_two_steps(calls, notes, evidence, broken):
    assert run(TWO, calls, notes, evidence) == broken


def test_taken_counts_as_told_complete_in_a_cell():
    facts = facts_of(TWO, [TX8], [b(6100)])
    transfer = SENT8(facts)[0]
    assert [cell(facts, transfer, 0, t) for t in (10, 3000, 7000, 9000)] == [1, 4, 5, 8]
