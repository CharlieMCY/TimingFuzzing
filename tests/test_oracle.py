"""Tests of the oracle on constructed records (docs/record.md, docs/contract.md)."""

import pytest

from host.contracts import DRIVERS, answer_of
from host.oracle import judge

UNIT = 1000
"""Cycles of one data unit in the constructed records."""

UART = {"calls": [{"call": "tx", "type": "start", "return": {"ok": 0, "full": -16}},
                  {"call": "abort", "type": "stop", "return": {"ok": 0, "idle": -14}, "reports": "request"}],
        "notifications": {"whole": ["DONE"], "cut": ["ABORTED"], "taken": None, "flushed": None}, "capacity": 1}
"""One request at a time; a stop is refused with nothing open and tells the end of each request."""
HAL = {"calls": [{"call": "tx", "type": "start", "return": {"ok": 0, "full": None}},
                 {"call": "abort", "type": "stop", "return": {"ok": 0, "idle": None}, "reports": "stop"},
                 {"call": "state", "type": "query", "return": {"busy": 33, "idle": 32}}],
       "notifications": {"whole": ["Cplt"], "cut": ["Abort", "Error"], "taken": None, "flushed": None}, "capacity": None}
"""Nothing said on a refusal; a stop tells its own end; a query."""
OPEN = {"calls": [{"call": "tx", "type": "start", "return": {"ok": 0, "full": None}},
                  {"call": "abort", "type": "stop", "return": {"ok": 0, "idle": 0}, "reports": None}],
        "notifications": {"whole": ["Cplt"], "cut": ["Abort"], "taken": None, "flushed": None}, "capacity": 1}
"""The documentation does not say how a stop tells the end."""
TWO = {"calls": [{"call": "tx", "type": "start", "return": {"ok": 0, "full": -16}},
                 {"call": "abort", "type": "stop", "return": {"ok": 0, "idle": None}, "reports": "return"}],
       "notifications": {"whole": None, "cut": None, "taken": ["end1"], "flushed": ["end2"]}, "capacity": 1}
"""The end comes in two steps: the data is taken, then the device has sent everything."""
TX8 = ("tx", 8, 0, 50, 0)       # call, size, begin, end, return
STOP = ("abort", 0, 3000, 3090, 0)


def data_of(i):
    """The value that call i hands to the driver in every data unit: another one for every call."""
    return 40 * i + 7


def sent(i, count, begin, margin=15):
    """`count` data units of call i in a row from the time `begin`."""
    return [{"begin": begin + UNIT * n, "end": begin + UNIT * (n + 1), "margin": margin, "data": data_of(i)}
            for n in range(count)]


def record(calls, notes=(), units=(), data=True, lost=0):
    """A record with the calls (call, size, begin, end, return) and the notifications (name, time, request, amount)."""
    return {"speed": 80000, "frame": 0, "unit": UNIT, "lost": lost,
            "calls": [{"call": call, "size": size, "data": data_of(i) if data and size else None,
                       "place": "main", "gap": 0, "masked": 0, "begin": begin, "end": end, "callback": False, "return": value}
                      for i, (call, size, begin, end, value) in enumerate(calls)],
            "notifications": [{"name": name, "time": time, "request": request, "amount": amount}
                              for name, time, request, amount in notes],
            "wire": None if units is None else list(units)}


@pytest.mark.parametrize("contract, calls, notes, units", [
    (UART, [TX8], [("DONE", 8200, 0, 8)], sent(0, 8, 100)),
    (UART, [TX8, STOP], [("ABORTED", 3300, 0, 3)], sent(0, 3, 100)),
    (UART, [TX8, ("tx", 4, 3000, 3050, -16)], [("DONE", 8200, 0, 8)], sent(0, 8, 100)),           # busy
    (UART, [TX8, ("tx", 4, 8050, 8150, -16)], [("DONE", 8200, 0, 8)], sent(0, 8, 100)),           # the data ends during the call
    (UART, [TX8, ("tx", 4, 8050, 8150, 0)], [("DONE", 8200, 0, 8), ("DONE", 12400, 1, 4)], sent(0, 8, 100) + sent(1, 4, 8200)),
    (UART, [("abort", 0, 0, 90, -14)], [], []),
    (UART, [TX8, STOP, ("tx", 4, 4000, 4050, 0)], [("ABORTED", 3300, 0, 3), ("DONE", 8200, 2, 4)], sent(0, 3, 100) + sent(2, 4, 4100)),
    (HAL, [TX8, ("state", 0, 3000, 3020, 33), ("state", 0, 9000, 9020, 32)], [("Cplt", 8200, None, None)], sent(0, 8, 100)),
    (HAL, [TX8, STOP], [("Abort", 3300, None, None)], sent(0, 3, 100)),
    (HAL, [STOP], [("Abort", 3300, None, None)], []),                                              # nothing to stop
    (OPEN, [TX8, STOP, ("tx", 4, 4000, 4050, 0)], [("Cplt", 8200, None, None)], sent(0, 3, 100) + sent(2, 4, 4100)),
    (OPEN, [TX8, STOP], [("Abort", 3300, None, None)], sent(0, 3, 100)),
    (TWO, [TX8], [("end1", 7200, None, None), ("end2", 8200, None, None)], sent(0, 8, 100)),
    (TWO, [TX8, ("tx", 4, 7300, 7350, 0)], [("end1", 7200, None, None), ("end1", 11200, None, None), ("end2", 12200, None, None)],
     sent(0, 8, 100) + sent(1, 4, 8100)),                                                          # the next one after "taken"
])
def test_kept_promises(contract, calls, notes, units):
    assert judge(record(calls, notes, units), contract) == []


@pytest.mark.parametrize("contract, calls, notes, units, broken", [
    (UART, [TX8], [("DONE", 5000, 0, 8)], sent(0, 8, 100),
     ["line: data after the end of its request was told", "said: complete, before all data was transferred"]),
    (UART, [TX8, ("tx", 4, 3000, 3050, 0)], [("DONE", 8200, 0, 8), ("DONE", 12200, 1, 4)], sent(0, 8, 100) + sent(1, 4, 8100),
     ["said: start accepted, had to be refused"]),
    (UART, [("tx", 8, 0, 50, -16)], [], [], ["said: start refused, had to be accepted"]),
    (UART, [TX8, ("tx", 4, 3000, 3050, -5)], [("DONE", 8200, 0, 8)], sent(0, 8, 100), ["said: start refused with another code"]),
    (UART, [TX8, ("abort", 0, 3000, 3090, -14)], [("DONE", 8200, 0, 8)], sent(0, 8, 100), ["said: stop refused, had to be accepted"]),
    (UART, [("abort", 0, 0, 90, 0)], [], [], ["said: stop accepted, had to be refused"]),
    (UART, [TX8], [("ABORTED", 8200, 0, 8)], sent(0, 8, 100), ["said: ended early, but nothing stopped it"]),
    (UART, [TX8], [("DONE", 8200, 0, 7)], sent(0, 8, 100), ["said: wrong amount"]),
    (UART, [TX8, STOP], [("ABORTED", 3300, 0, 5)], sent(0, 3, 100), ["said: wrong amount"]),
    (HAL, [TX8, ("state", 0, 9000, 9020, 33)], [("Cplt", 8200, None, None)], sent(0, 8, 100), ["said: busy, but no request is in work"]),
    (HAL, [TX8, ("state", 0, 3000, 3020, 32)], [("Cplt", 8200, None, None)], sent(0, 8, 100), ["said: idle, but a request is in work"]),
    (UART, [TX8], [], sent(0, 8, 100), ["end: never reported"]),
    (UART, [TX8], [("DONE", 8200, 0, 8), ("DONE", 9000, 0, 8)], sent(0, 8, 100), ["end: reported more than once"]),
    (UART, [TX8], [("DONE", 8200, 0, 8), ("DONE", 9000, None, None)], sent(0, 8, 100), ["end: reported without an open request"]),
    (UART, [TX8, ("tx", 4, 3000, 3050, -16)], [("DONE", 8200, 0, 8), ("DONE", 9000, 1, 4)], sent(0, 8, 100),
     ["end: reported for a refused request"]),
    (HAL, [STOP], [], [], ["end: stop accepted, never reported"]),
    (UART, [TX8], [("DONE", 9000, 0, 8)], sent(0, 5, 100), ["line: data missing", "said: complete, before all data was transferred"]),
    (UART, [TX8], [("DONE", 9200, 0, 8)], sent(0, 8, 100) + [{"begin": 8300, "end": 9100, "margin": 15, "data": 999}],
     ["line: data of no request"]),
    (UART, [TX8], [("DONE", 9200, 0, 8)], sent(0, 9, 100), ["line: data of no request"]),                                  # one more
    (UART, [TX8, ("tx", 4, 8300, 8350, 0)], [("DONE", 8200, 0, 8), ("DONE", 13300, 1, 4)],
     sent(0, 8, 100) + sent(1, 1, 8150) + sent(1, 4, 9200), ["line: data of no request"]),         # before its start
    (UART, [TX8], [("DONE", 8200, 0, 8), ("OTHER", 8300, None, None)], sent(0, 8, 100), []),             # says nothing
    (UART, [TX8, ("tx", 4, 3000, 3050, -16)], [("DONE", 12200, 0, 8)], sent(0, 8, 100) + sent(1, 4, 8100),
     ["line: data of a refused request"]),
    (TWO, [TX8], [("end1", 7200, None, None), ("end2", 6000, None, None)], sent(0, 8, 100), ["said: flushed, before all data was transferred"]),
    (TWO, [TX8], [("end1", 7200, None, None)], sent(0, 8, 100), ["end: flushed never reported"]),
    (TWO, [TX8], [("end1", 7200, None, None), ("end2", 8200, None, None), ("end2", 9000, None, None)], sent(0, 8, 100),
     ["end: flushed reported with nothing sent"]),
])
def test_broken_promises(contract, calls, notes, units, broken):
    assert judge(record(calls, notes, units), contract) == broken


def test_data_after_the_end_of_its_request_was_told():
    units = sent(0, 3, 100) + sent(0, 1, 5000)
    bad = judge(record([TX8, STOP], [("ABORTED", 3300, 0, 3)], units), UART)
    assert "line: data after the end of its request was told" in bad


def test_a_call_in_a_callback_can_lie_inside_the_stop_that_it_follows():
    """The stop tells the end of the request in a callback, and the next start is made there."""
    calls = [TX8, ("abort", 0, 3000, 3500, 0), ("tx", 4, 3250, 3300, 0)]
    notes = [("ABORTED", 3200, 0, 3), ("DONE", 7500, 2, 4)]
    assert judge(record(calls, notes, sent(0, 3, 100) + sent(2, 4, 3400)), UART) == []


THREE = {**UART, "capacity": 3}
"""Three requests at a time."""


def test_a_notification_that_names_no_request_is_only_counted_while_several_are_open():
    calls = [("tx", 2, 0, 50, 0), ("tx", 2, 100, 150, 0)]
    late_first = sent(1, 2, 200) + sent(0, 2, 2200)         # the second request leaves the device first
    unnamed = [("DONE", 2300, None, None), ("DONE", 4300, None, None)]
    assert judge(record(calls, unnamed, late_first), THREE) == []
    named = [("DONE", 2300, 0, None), ("DONE", 4300, 1, None)]      # the same times, with the wrong requests
    assert judge(record(calls, named, late_first), THREE) == [
        "line: data after the end of its request was told", "said: complete, before all data was transferred"]
    # Nor is it known whose end the next one is: its amount is that of the first request.
    calls = [("tx", 3, 0, 50, 0), ("tx", 2, 100, 150, 0)]
    late_first = sent(1, 2, 200) + sent(0, 3, 2200)
    assert judge(record(calls, [("DONE", 2300, None, 2), ("DONE", 5300, None, 3)], late_first), THREE) == []
    # Their number is checked as before.
    assert judge(record(calls, unnamed[:1], late_first), THREE) == ["end: never reported"]
    assert judge(record(calls, unnamed + [("DONE", 5000, None, None)], late_first), THREE) == ["end: reported without an open request"]
    # With one request open it is the end of that request.
    assert judge(record([("tx", 2, 0, 50, 0)], [("DONE", 1000, None, None)], sent(0, 2, 200)), THREE) == [
        "line: data after the end of its request was told", "said: complete, before all data was transferred"]


def test_data_units_without_data_go_to_the_requests_in_their_order():
    pulses = [{"begin": 100 + UNIT * n, "end": 100 + UNIT * (n + 1), "margin": 15, "data": None} for n in range(3)]
    done = [("DONE", 3200, 0, 3)]
    assert judge(record([("tx", 3, 0, 50, 0)], done, pulses, data=False), UART) == []
    assert judge(record([("tx", 3, 0, 50, 0)], done, pulses[:2], data=False), UART) == \
        ["line: data missing", "said: complete, before all data was transferred"]


def test_a_unit_is_told_by_its_data_only_where_the_output_carries_data():
    # A timer: each call hands over a value, its time, and the line shows none.
    high = [{"begin": 100, "end": 5100, "margin": 15, "data": None}]
    assert judge(record([("tx", 1, 0, 50, 0)], [("DONE", 5200, None, None)], high), UART) == []
    assert judge(record([("tx", 1, 0, 50, 0)], [("DONE", 5200, None, None)], high + [{**high[0], "begin": 6000, "end": 7000}]),
                 UART) == ["line: data of no request"]
    # A damaged unit is the data of no request, also when it is the only one on the line.
    damaged = [{"begin": 100, "end": 1100, "margin": 15, "data": -1}]
    assert judge(record([("tx", 1, 0, 50, 0)], [("DONE", 1200, 0, 1)], damaged), UART) == [
        "line: data missing", "line: data of no request", "said: complete, before all data was transferred"]


def test_a_record_without_data_units_is_judged_by_what_the_driver_told():
    assert judge(record([TX8], [("DONE", 8200, 0, 8)], None), UART) == []
    early = judge(record([TX8, ("tx", 4, 3000, 3050, 0)], [("DONE", 8200, 0, 8), ("DONE", 12200, 1, 4)], None), UART)
    assert early == ["said: start accepted, had to be refused"]


def test_a_round_without_a_reply_or_with_lost_notifications():
    silent = record([TX8])
    silent.update(calls=None, notifications=None, lost=None)
    assert judge(silent, UART) == ["no reply"]
    assert judge(record([TX8], [("DONE", 8200, 0, 8)], sent(0, 8, 100), lost=2), UART) == ["notifications lost"]


def test_a_call_that_was_not_made_says_nothing():
    assert judge(record([TX8, ("tx", 4, 3000, 3050, None)], [("DONE", 8200, 0, 8)], sent(0, 8, 100)), UART) == []


@pytest.mark.parametrize("driver", DRIVERS)
def test_the_contract_of_every_driver_can_be_judged_with(driver):
    contract = answer_of(driver)
    calls = [(call["call"], 0, 100 * n, 100 * n + 50, None) for n, call in enumerate(contract["calls"])]
    assert judge(record(calls, units=None), contract) == []
