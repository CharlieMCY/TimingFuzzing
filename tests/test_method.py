"""Tests of the test cases of the five methods and of what a round shows them (docs/method.md)."""

import json
import random

import pytest

from host import oracle
from host.contracts import answer_of
from host.method import (CALLS_MAX, CALLS_MIN, FIRST, Cases, Form, change, combinations, computed, first_cases, marks, moments,
                         reading, retime, sequence)

CPU = 80_000_000
BENCH = json.load(open("configs/bench.json", encoding="utf-8"))
BIT = CPU / 1_000_000


def form_of(driver):
    return Form(BENCH["forms"][BENCH["drivers"][driver]], answer_of(driver), CPU)


@pytest.mark.parametrize("driver", ["zephyr-uart-tx", "hal-can-tx", "nuttx-oneshot", "zephyr-dma", "rtthread-uart-tx"])
def test_every_case_is_one_that_the_target_takes(driver):
    form, rng = form_of(driver), random.Random(3)
    cases = first_cases(rng, form)
    assert len(cases) == FIRST
    for _ in range(2000):
        cases.append(rng.choice([retime, change, sequence])(rng, form, rng.choice(cases)))
    for case in cases:
        calls = case["calls"]
        assert case["speed"] in form.speeds and CALLS_MIN <= len(calls) <= CALLS_MAX
        assert (calls[0]["place"], calls[0]["gap"], calls[0]["masked"]) == ("main", 0, 0)
        starts = [call for call in calls if form.calls[call["call"]] == "start"]
        values = [call["data"] for call in starts]
        assert values == [None] * len(starts) if form.data is None else len(set(values)) == len(values)
        assert all(form.data is None or form.data[0] <= value <= form.data[1] for value in values)
        for call in calls:
            assert (1 <= call["size"] <= form.most) if call in starts else (call["size"], call["data"]) == (0, None)
            assert 0 <= call["masked"] <= call["gap"] and (call["place"] == "masked") == (call["masked"] > 0)


def test_the_first_cases_are_those_of_the_seed_for_every_method():
    form = form_of("zephyr-uart-tx")
    makers = [Cases(random.Random("cases 1"), form, kept, aimed) for kept in (False, True) for aimed in (False, True)]
    first = [[maker.next()[0] for _ in range(FIRST)] for maker in makers]
    assert first[0] == first[1] == first[2] == first[3]
    kinds = [[form.calls[call["call"]] for call in case["calls"]] for case in first[0][:3]]
    assert kinds == [["start", "start"], ["start", "stop"], ["start", "stop", "start"]]
    again = Cases(random.Random("cases 1"), form, False, False)           # `random` and `observation`: the same cases
    assert [again.next()[0] for _ in range(40)] == first[0] + [makers[0].next()[0] for _ in range(40 - FIRST)]
    assert len(first_cases(random.Random(1), form_of("rtthread-uart-tx"))) == FIRST    # a driver without a stop


def test_the_computed_time_of_a_request():
    uart, timer, dma = form_of("zephyr-uart-tx"), form_of("nuttx-oneshot"), form_of("zephyr-dma")
    assert uart.time(115200, 8, 0xA5) == pytest.approx(80 * CPU / 115200)
    assert uart.units(115200, 2, 1) == [(0, pytest.approx(10 * CPU / 115200)), (pytest.approx(10 * CPU / 115200), pytest.approx(20 * CPU / 115200))]
    assert timer.time(1_000_000, 1, 200) == 200 * BIT          # a timer: as many clocks as the value of its data
    assert dma.time(80_000_000, 3, None) == 3 * 320
    assert form_of("hal-can-tx").time(500000, 8, 1) == (44 + 64) * CPU / 500000


def call(name, size, data, begin, end, value, place="main"):
    return {"call": name, "size": size, "data": data, "place": place, "gap": 0, "masked": 0,
            "begin": begin, "end": end, "callback": place == "callback", "return": value}


def unit(begin, end, data, margin=10):
    return {"begin": begin, "end": end, "margin": margin, "data": data}


def round_of(calls, notes, wire):
    return {"speed": 115200, "frame": 0, "unit": 10 * CPU / 115200, "calls": calls, "lost": 0, "wire": wire,
            "notifications": [{"name": name, "time": time, "request": request, "amount": amount}
                              for name, time, request, amount in notes]}


def test_the_cells_of_a_request_at_a_call():
    contract = answer_of("zephyr-uart-tx")
    calls = [call("uart_tx", 2, 1, 100, 200, 0),
             call("uart_tx", 1, 2, 5000, 5100, -16),            # while the data moves
             call("uart_tx_abort", 0, None, 13900, 14100, -14),  # the data ends during the call
             call("uart_tx", 1, 3, 20000, 20100, 0, "masked")]  # the data has ended and its end is told
    wire = [unit(300, 7000, 1), unit(7000, 14000, 1), unit(20200, 27000, 3)]
    record = round_of(calls, [("UART_TX_DONE", 14500, 0, 2), ("UART_TX_DONE", 27100, 3, 1)], wire)
    seen = reading(record, contract)
    assert moments(seen) == {0: (300, 14000), 3: (20200, 27000)}
    assert combinations(record, seen) == {("uart_tx", "uart_tx", "main", False, 4, 4),
                                          ("uart_tx", "uart_tx_abort", "main", False, 4, 7),
                                          ("uart_tx", "uart_tx", "masked", True, 8, 8)}
    told = reading({**record, "wire": None}, contract)             # by what the driver says: S4, S8 and S9 alone
    assert moments(told) == {0: (-oracle.INF, 14500), 3: (-oracle.INF, 27100)}
    assert {(entry, back) for *_, entry, back in combinations(record, told)} == {(4, 4), (8, 8)}
    assert marks(seen, form_of("zephyr-uart-tx"), 115200, 3) == [300, 14000, 14500]


def test_a_request_with_an_end_that_is_not_known_gives_no_combination_after_it():
    contract = {**answer_of("zephyr-uart-tx"), "capacity": 3}
    calls = [call("uart_tx", 1, 1, 100, 200, 0), call("uart_tx", 1, 2, 300, 400, 0),
             call("uart_tx_abort", 0, None, 500, 600, -14), call("uart_tx_abort", 0, None, 9000, 9100, -14)]
    record = round_of(calls, [("UART_TX_DONE", 8000, None, None)], [unit(700, 7000, 1), unit(7000, 14000, 2)])
    seen = reading(record, contract)
    assert seen.mixed == {0: 8000, 1: 8000}
    assert {(c, back) for _, c, _, _, _, back in combinations(record, seen)} == {("uart_tx", 1), ("uart_tx_abort", 1)}


def test_the_computed_data_of_a_round():
    contract, form = answer_of("zephyr-uart-tx"), form_of("zephyr-uart-tx")
    byte = 10 * CPU / 115200
    calls = [call("uart_tx", 4, 1, 1000, 1100, 0), call("uart_tx_abort", 0, None, 1000 + 1.5 * byte, 1200 + 1.5 * byte, 0),
             call("uart_tx", 2, 2, 60000, 60100, -16)]
    record = round_of(calls, [("UART_TX_ABORTED", 1300 + 1.5 * byte, 0, 2)], None)
    wire = computed(record, contract, form)
    assert [(u["begin"], u["end"], u["data"]) for u in wire] == [(1000, pytest.approx(1000 + byte), 1),
                                                               (pytest.approx(1000 + byte), pytest.approx(1000 + 2 * byte), 1)]
    assert wire[1]["margin"] == pytest.approx(20 / 2 + 100)       # half a cycle for each of 20 clocks, and the call
    judged = {**record, "wire": wire}
    assert oracle.judge(judged, contract, line=False) == ["said: start refused, had to be accepted"]
    timer = round_of([call("ioctl(OSIOC_START)", 1, 200, 0, 800, 0)], [], None)
    timer["speed"] = 1_000_000
    assert [(u["begin"], u["end"]) for u in computed(timer, answer_of("nuttx-oneshot"), form_of("nuttx-oneshot"))] == [(0, 200 * BIT)]


def test_question_1_is_asked_only_of_an_observed_line():
    contract = answer_of("zephyr-uart-tx")
    record = round_of([call("uart_tx", 1, 1, 100, 200, 0)], [("UART_TX_DONE", 9000, 0, 1)], [unit(300, 7000, 1), unit(7000, 8000, 9)])
    assert oracle.judge(record, contract) == ["line: data of no request"]
    assert oracle.judge(record, contract, line=False) == []


def test_saved_cases_and_the_placing_by_key_moments():
    contract, form = answer_of("zephyr-uart-tx"), form_of("zephyr-uart-tx")
    case = {"speed": 115200, "calls": [{"call": "uart_tx", "size": 2, "data": 1, "place": "main", "gap": 0, "masked": 0},
                                       {"call": "uart_tx", "size": 1, "data": 2, "place": "main", "gap": 4800, "masked": 0}]}
    calls = [call("uart_tx", 2, 1, 100, 200, 0), call("uart_tx", 1, 2, 5000, 5100, -16)]
    record = round_of(calls, [("UART_TX_DONE", 14500, 0, 2)], [unit(300, 7000, 1), unit(7000, 14000, 1)])
    kept = Cases(random.Random(1), form, kept=True, aimed=True)
    assert kept.seen(case, record, reading(record, contract), []) == 1 and kept.seen(case, record, reading(record, contract), []) == 0
    assert kept.seen(case, record, reading(record, contract), ["said: x"]) == 1      # a new set of broken promises
    assert kept.lengths == {"uart_tx": 100}
    kept.count = FIRST
    for _ in range(200):
        made, how = kept.next()
        if how == "time":                       # the call lies next to a key moment of the request before it
            entry = 5000 + made["calls"][1]["gap"] - 4800
            assert any(entry - 200 <= moment <= entry + 200 for moment in (300, 14000, 14500))
    free = Cases(random.Random(1), form, kept=False, aimed=False)
    assert free.seen(case, record, reading(record, contract), ["said: x"]) == 0 and not free.saved
    plan = Cases(random.Random(1), form, kept=False, aimed=True)        # `theoretical`: by the computed moments
    plan.count = FIRST
    plan.lengths = {"uart_tx": 100, "uart_tx_abort": 100}
    for _ in range(50):
        made, how = plan.next()
        assert how == "new" and CALLS_MIN <= len(made["calls"]) <= CALLS_MAX
