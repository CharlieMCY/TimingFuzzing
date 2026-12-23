"""Tests of the campaign, its logs, the report, the audit and the sweep on the
simulated bench of tests/sim.py."""

import io
import json

import pytest

from host import audit, campaign, report, sweep
from host.campaign import COMPARED, EVIDENCE, METHODS, PAUSE
from host.contracts import CONTRACTS
from host.method import CALLBACK, IN_CALLBACK, MAIN, MASKED, SEEDS
from host.protocol import Board, seal
from host.rounds import CPU, Seen, lost, parse, signal_of, verdict
from host.serialport import Port

from fakes import fake_board
from sim import LENGTH, SPACE, Bench

UART, SIGNAL = CONTRACTS["zephyr-uart-tx"], signal_of("zephyr-uart-tx")
KEPT = {"state", "full"}
"""The methods that save cases by state coverage."""


def run(bench, method="full", seed=1, rounds=120, found=None):
    """The rounds of a campaign with `rounds` test cases."""
    log = io.StringIO()
    METHODS[method](bench, UART, SIGNAL, seed, rounds, log, found)
    return [json.loads(line) for line in log.getvalue().splitlines()]


def cases(records):
    return [(r["speed"], r["steps"]) for r in records if r["by"] != "retest"]


def write(path, records, build="zephyr-uart-tx-fixed", method="full", seed=1):
    head = {"build": build, "method": method, "seed": seed, "rounds": len(records), "image_sha256": "",
            "evidence": EVIDENCE[method], "observer_hz": 16000000}
    path.write_text("".join(json.dumps(r) + "\n" for r in [head, *records]))
    return str(path)


def test_parse():
    calls, notes = parse([(0, 8, 0, 0), (1, 0, 500, 0)], "R 7 2 10 60 0 0 560 650 -14 0 0 2 D 0 8 900 A -1 -1 950")
    assert [(c.i, c.kind, c.size, c.t_in, c.t_out, c.rc) for c in calls] == [(0, 0, 8, 10, 60, 0),
                                                                           (1, 1, 0, 560, 650, -14)]
    assert [(n.kind, n.owner, n.amount, n.t) for n in notes] == [("D", 0, 8, 900), ("A", None, None, 950)]
    steps = [(0, 8, 0, 0), (1, 0, 500, 200), (0, 8, 0, IN_CALLBACK), (0, 3, 0, IN_CALLBACK)]
    calls, _ = parse(steps, "R 7 4 10 60 0 0 560 950 0 0 700 900 0 1 5000 5050 0 0 0 0")      # the last found no callback
    assert [(c.place, c.inside) for c in calls] == [(MAIN, None), (MASKED, None), (CALLBACK, 1), (MAIN, None)]


def test_an_archived_image_is_used_when_there_is_no_build(tmp_path, monkeypatch):
    monkeypatch.setenv("OUT", str(tmp_path / "build"))
    monkeypatch.setattr(campaign, "IMAGES", str(tmp_path))
    built, archived = tmp_path / "build/hal-dma-1.13.5/zephyr/zephyr.hex", tmp_path / "hal-dma-1.13.5.hex"
    assert campaign.image_of("hal-dma-1.13.5") == str(built)
    archived.touch()
    assert campaign.image_of("hal-dma-1.13.5") == str(archived)
    built.parent.mkdir(parents=True)
    built.touch()
    assert campaign.image_of("hal-dma-1.13.5") == str(built)


def test_the_build_of_another_framework_is_found(tmp_path, monkeypatch):
    monkeypatch.setenv("OUT", str(tmp_path / "build"))
    monkeypatch.setattr(campaign, "IMAGES", str(tmp_path))
    built, archived = tmp_path / "build/chibios-spi-21.11.5/image.hex", tmp_path / "chibios-spi-21.11.5.hex"
    archived.touch()
    assert campaign.image_of("chibios-spi-21.11.5") == str(archived)
    built.parent.mkdir(parents=True)
    built.touch()
    assert campaign.image_of("chibios-spi-21.11.5") == str(built)


# ---- the campaign -----------------------------------------------------------

def test_every_round_is_logged_with_both_sides():
    bench = Bench()
    records = run(bench)
    assert len(records) == 120 == len(bench.rounds)
    for record, (speed, settle, steps) in zip(records, bench.rounds):
        assert set(record) == {"by", "speed", "steps", "reply", "wire"} and record["speed"] == speed
        assert [tuple(step) for step in record["steps"]] == steps and 3 <= len(steps) <= 9
        assert steps[0][2:] == (0, 0) and steps[-1][:2] == (0, 8) and steps[-1][2] >= PAUSE     # the last request, long after
        assert record["wire"]["hz"] == 16000000 and record["wire"]["channels"][2:] == [None, None]
        assert Seen(UART, SIGNAL, record).trouble is None


def test_the_methods_without_the_observer_never_use_it():
    for method in METHODS:
        bench = Bench()
        records = run(bench, method, rounds=40)
        watching = EVIDENCE[method] == "wire"
        assert bench.observed == (len(records) if watching else 0)
        assert all((record["wire"] is not None) == watching for record in records)


def test_the_firmware_starts_again_before_every_round():
    for options in ({}, {"stuck": True}):
        for method in COMPARED:
            bench = Bench(**options)
            records = run(bench, method, rounds=20)
            assert bench.restarts == len(records) == len(bench.rounds)


def test_a_damaged_reset_is_sent_again(board):
    board_fd, path = board
    replies = {"RESET": ["ERR 0 RX_ERROR", "OK"], "PING": [f"T 2 hal-uart-tx-1.13.5 {CPU}"]}
    answer = lambda request: (seal(replies[request].pop(0)) + "\n").encode()
    with fake_board(board_fd, answer) as seen, Port(path, quiet=0.05) as port:
        target = campaign.Target.__new__(campaign.Target)
        target.build, target.port, target.board = "hal-uart-tx-1.13.5", port, Board(port)
        target.restart()
    assert seen.requests == ["RESET", "RESET", "PING"]


def test_a_round_whose_reply_was_lost_runs_again_after_a_restart(board):
    """The round may have run before its R line was lost: the driver starts
    afresh before the round is sent again."""
    board_fd, path = board
    ping = seal(f"T 2 hal-uart-tx-1.13.5 {CPU}")
    replies = {"RUN": ["R 1 1 0 5 0 0 0 0 *0000", seal("R 1 1 0 5 0 0 0 0")], "PING": [ping, ping], "RESET": [seal("OK")]}
    answer = lambda request: (replies[request.split()[0]].pop(0) + "\n").encode()
    with fake_board(board_fd, answer) as seen, Port(path, quiet=0.05) as port:
        target = campaign.Target.__new__(campaign.Target)
        target.build, target.port, target.board = "hal-uart-tx-1.13.5", port, Board(port)
        target.round_id, target.observer = 0, None
        reply, capture = target.run(115200, 1000, [(0, 8, 0, 0)], observe=False)
    assert [request.split()[0] for request in seen.requests] == ["RUN", "PING", "RESET", "PING", "RUN"]
    assert seen.requests[0] == seen.requests[-1] and reply == "R 1 1 0 5 0 0 0 0" and capture is None


def test_all_methods_start_from_the_same_random_cases_and_then_go_their_own_way():
    logs = {method: run(Bench(), method) for method in METHODS}
    shapes = {method: [(r["speed"], r["steps"]) for r in records] for method, records in logs.items()}
    for method in METHODS:
        assert shapes[method][:SEEDS] == shapes["random"][:SEEDS]
        assert shapes[method][SEEDS:] != shapes["full"][SEEDS:] or method == "full"
        assert {r["by"] for r in logs[method]} == ({"new", "time", "change", "sequence"} if method in KEPT else {"new"})
    first = [[UART.calls[step[0]].__class__.__name__ for step in steps[:-1]] for _, steps in shapes["full"][:3]]
    assert first == [["Start", "Start"], ["Start", "Stop"], ["Start", "Stop", "Start"]]
    assert shapes["observation"] == shapes["random"]        # the same cases, judged by other evidence


def test_random_cases_make_each_call_from_every_place():
    places = set()
    for r in run(Bench(), "random"):
        calls, _ = parse(r["steps"], r["reply"])
        places |= {(c.kind, c.place) for c in calls}
    assert places == {(kind, place) for kind in (0, 1) for place in (MAIN, MASKED, CALLBACK)}


def test_the_first_round_of_each_kind_of_alarm_is_repeated():
    records = run(Bench(told="data"), "observation", rounds=200)            # the report of every request is early
    kinds, expected = set(), []
    for record in (r for r in records if r["by"] != "retest"):
        expected.append(("new", record["steps"]))
        kind = tuple(verdict(UART, SIGNAL, record, "wire"))
        if kind not in kinds:
            kinds.add(kind)
            expected += [("retest", record["steps"])] * 3
    assert len(kinds) > 1 and [(r["by"], r["steps"]) for r in records] == expected and len(cases(records)) == 200
    assert {r["by"] for r in run(Bench(told="data"), "state", rounds=60)} == {"new", "retest", "time", "change", "sequence"}


def test_a_dead_firmware_is_logged_and_tried_again():
    records = run(Bench(dead=(3,)), rounds=10)
    assert [r["reply"] is None for r in records].index(True) == 2 and records[2]["wire"] is None
    assert [r["by"] for r in records[3:7]] == ["retest"] * 3 + ["new"]
    assert all(r["steps"] == records[2]["steps"] and r["reply"] for r in records[3:6])
    assert all(verdict(UART, SIGNAL, records[2], source) == ["no reply"] for source in ("reports", "model", "wire"))


def test_a_software_record_without_all_notifications_is_no_evidence():
    record = run(Bench(), "random", rounds=8)[1]
    fields = record["reply"].split()
    fields[3 + 4 * len(record["steps"])] = "1"
    broken = {**record, "reply": " ".join(fields)}
    assert not lost(record) and lost(broken)
    assert all(verdict(UART, SIGNAL, broken, source) is None for source in ("reports", "model", "wire"))
    assert all(report.judged(UART, SIGNAL, broken, source) == (None, set(), "the target could not store all notifications")
               for source in ("reports", "model", "wire"))


def test_without_a_capture_only_the_software_side_teaches():
    records = run(Bench(watch=False), "full", rounds=30)
    assert {r["by"] for r in records} == {"new"} and all(r["wire"] is None for r in records)
    assert all(verdict(UART, SIGNAL, r, "wire") is None and verdict(UART, SIGNAL, r, "model") == [] for r in records)


def test_random_and_observation_run_the_same_cases_whatever_they_find():
    """Every report of this driver is early: only the capture shows it, and the repeats come on top."""
    found = io.StringIO()
    seen, blind = run(Bench(told="data"), "observation", rounds=80, found=found), run(Bench(told="data"), "random", rounds=80)
    assert cases(seen) == cases(blind) and len(blind) == 80 < len(seen)
    listed = [json.loads(line) for line in found.getvalue().splitlines()]
    assert len(listed) == len(seen)                         # every round of this driver has an alarm
    for entry in listed:
        record = seen[entry["line"] - 2]                    # the head of a log is its first line
        assert (entry["by"], entry["speed"], entry["steps"]) == (record["by"], record["speed"], record["steps"])
        assert entry["broken"] == verdict(UART, SIGNAL, record, "wire") != []
    nothing = io.StringIO()
    run(Bench(), "full", rounds=40, found=nothing)
    assert nothing.getvalue() == ""


def test_the_theoretical_method_places_a_call_in_each_random_case():
    plain, placed = cases(run(Bench(), "random", rounds=60)), cases(run(Bench(), "theoretical", rounds=60))
    assert plain[:SEEDS] == placed[:SEEDS] and plain[SEEDS] != placed[SEEDS]
    speed, steps = plain[SEEDS]
    assert placed[SEEDS][0] == speed and [x[:2] for x in placed[SEEDS][1]] == [x[:2] for x in steps]
    assert sum(x != y for x, y in zip(placed[SEEDS][1], steps)) == 1


def test_a_run_goes_on_while_it_finds_something_new(monkeypatch):
    now = iter(range(10**9))                                # every look at the clock is one second later
    monkeypatch.setattr(campaign.time, "monotonic", lambda: next(now))

    def made(hours, method="full", rounds=40):
        return METHODS[method](Bench(), UART, SIGNAL, 1, rounds, io.StringIO(), None, hours)

    assert made(0) == 40 < made(1) and made(1, "random") == 40                 # without saved cases nothing is new
    assert made(100 / 3600) < made(1)                                          # and not longer than it may


# ---- the report -------------------------------------------------------------

ROUNDS = {"right": 400, "slow": 400, "early": 400, "narrow": 1000}


@pytest.fixture(scope="module")
def results(tmp_path_factory):
    """Four simulated drivers, each run with the five methods."""
    folder = tmp_path_factory.mktemp("logs")
    drivers = {"right": {}, "slow": {"free": "line", "lag": 3000}, "early": {"told": "data"},
               "narrow": {"free": 300, "late": 4000}}
    paths = [write(folder / f"{name}.{method}.jsonl", run(Bench(**options), method, rounds=ROUNDS[name]),
                   f"zephyr-uart-tx-{name}", method)
             for name, options in drivers.items() for method in COMPARED]
    return report.summarize(paths), paths


def test_a_right_driver_gets_no_alarm(results):
    for method in COMPARED:
        s = results[0]["zephyr-uart-tx-right", method]
        assert (s.rounds, s.alarms, s.retests, s.first, dict(s.kinds)) == (400, 0, 0, [None], {}) and not s.blind
        assert len(s.states) > 2


def test_each_method_counts_the_states_that_its_evidence_tells_apart(results):
    """By the reports alone a request is on the line until the driver tells its end.
    They never show data that has not begun (cells 1 to 3) or data on the line
    after the end was told (5 and 6); data that has ended before the driver tells
    it (7) only at the moment it tells it, as at the return of a stop."""
    cells = {method: {cell for state in results[0]["zephyr-uart-tx-narrow", method].states for cell in state[-2:]}
             for method in COMPARED}
    assert cells["random"] <= {4, 7, 8, 9}
    assert cells["observation"] & {1, 2, 3, 5, 6} and cells["full"] & {1, 2, 3, 5, 6}


def test_reports_alone_raise_alarms_when_the_report_is_slow(results):
    """The driver takes the next request when the line is done, before it reports:
    by its reports it takes one while it is still busy. Whether these alarms are
    problems the audit decides."""
    software = results[0]["zephyr-uart-tx-slow", "random"]
    assert software.alarms > 20 and software.first[0] is not None
    assert set(software.kinds) <= {"said: start accepted, had to be refused", "said: stop refused, had to be accepted"}
    assert 0 < software.repeats <= software.retests <= 3 * 3
    for method in COMPARED[1:]:
        assert results[0]["zephyr-uart-tx-slow", method].alarms == 0


def test_reports_alone_miss_what_the_driver_reports_too_early(results):
    """The driver reports the end and takes the next request two units before the line is done."""
    software = results[0]["zephyr-uart-tx-early", "random"]
    assert software.alarms == 0 and software.first == [None] and not software.blind
    for method in COMPARED[1:]:
        s = results[0]["zephyr-uart-tx-early", method]
        assert s.alarms == s.rounds == 400 + s.retests and s.first == [1]
        assert "said: complete, before all data was transferred" in s.kinds
        assert 3 <= s.retests == s.repeats <= 3 * 7


def test_the_measured_moments_lead_to_a_narrow_window_after_a_late_start(results):
    """The line starts 50 us after the call; the driver takes the next request
    less than 4 us before the line is done."""
    by = {method: results[0]["zephyr-uart-tx-narrow", method] for method in COMPARED}
    assert by["theoretical"].alarms == 0 and by["theoretical"].first == [None]      # it expects the end 50 us early
    assert by["random"].alarms > 0
    assert by["full"].alarms > 5 * max(1, by["observation"].alarms)
    assert by["state"].alarms > by["observation"].alarms                            # saved cases alone help
    assert by["full"].first[0] <= min(by["state"].first[0], by["observation"].first[0])
    assert "said: start accepted, had to be refused" in by["full"].kinds


def test_examples_point_into_the_log(results):
    summary, paths = results
    for path in paths:
        for (build, method), s in report.summarize([path]).items():
            for own, (number, record) in s.example.items():
                assert json.loads(open(path).read().splitlines()[number - 1]) == record and own


def test_the_tables(results):
    text = report.tables(results[0])
    assert text[0] == "| Build | Method | Rounds | No evidence | Alarms | States | First | Retests |"
    rows = [line for line in text if line.startswith("| zephyr-uart-tx-")]
    assert [row.split(" | ")[1] for row in rows[:5]] == COMPARED and len([row for row in rows if "| full |" in row]) == 8
    assert "| Build | Broken promise, first round | random | theoretical | observation | state | full |" in text
    early = "| zephyr-uart-tx-early | said: complete, before all data was transferred | - | 1 | 1 | 1 | 1 |"
    narrow = next(row for row in rows if row.startswith("| zephyr-uart-tx-narrow | said: start accepted, had to be refused |"))
    assert early in text and narrow.split(" | ")[3] == "-" and narrow.split(" | ")[6].rstrip(" |").isdigit()
    early = next(row for row in rows if row.startswith("| zephyr-uart-tx-early | random | 400 | 0 | 0 | "))
    right = next(row for row in rows if row.startswith("| zephyr-uart-tx-right | full | 400 | 0 | 0 | "))
    assert early.endswith("| - | 0 of 0 |") and right.endswith("| - | 0 of 0 |")


def test_rounds_without_evidence_are_counted_apart(tmp_path):
    seen = run(Bench(watch=False), "observation", rounds=50)
    s = report.summarize([write(tmp_path / "blind.jsonl", seen, method="observation")])["zephyr-uart-tx-fixed", "observation"]
    assert (s.rounds, dict(s.blind), s.alarms) == (50, {"no capture": 50}, 0)
    assert report.tables({("zephyr-uart-tx-fixed", "observation"): s})[-1] == \
        "zephyr-uart-tx-fixed, observation, no evidence: no capture (50)"
    software = run(Bench(watch=False), "random", rounds=50)
    s = report.summarize([write(tmp_path / "software.jsonl", software, method="random")])["zephyr-uart-tx-fixed", "random"]
    assert (s.rounds, dict(s.blind)) == (50, {})                    # it needs no capture


# ---- the audit and the sweep ------------------------------------------------

NARROW = [(0, 8, 0, 0), (0, 4, 55250, 0), (1, 0, 3000, 0), (0, 8, 200000, 0)]
"""The second request comes 220 cycles before the line is done with the first,
and its call returns 120 cycles before that."""


def test_audit_shows_both_boards_and_every_source(monkeypatch):
    reply, capture = Bench(free=300).run(115200, 1000, NARROW)
    record = {"by": "time", "speed": 115200, "steps": NARROW, "reply": reply, "wire": capture}
    text = audit.describe("zephyr-uart-tx-before", 7, record).splitlines()
    assert text[:3] == ["zephyr-uart-tx-before, line 7, time: 115200 Hz, 694.444 cycles per clock",
                        "     cycle  call",
                        "        25  1  uart_tx, 8 units"]
    assert text[3].endswith("line: data unit 1 of call 1 begins") and abs(int(text[3].split()[0]) - 65) < 20
    for line in ["     55400  2  uart_tx, 4 units",
                 "     55500  2  returns 0",
                 "     55581       computed: data of call 1 complete at the earliest",
                 "     55781       notification D for call 1, 8 units",
                 "     58525  3  uart_tx_abort",
                 "     58575       notification X for call 2, 1 units",
                 "  17 data units on the line, 0 of no request",
                 "  -> by the reports: said: start accepted, had to be refused",
                 "  -> by the model: said: start accepted, had to be refused",
                 "  -> by the capture: said: start accepted, had to be refused"]:
        assert line in text
    ends = [line.split() for line in text if "line: data unit" in line and " ends, " in line]
    assert [(words[7], words[4], words[-2]) for words in ends] == [("1", "8", "27"), ("2", "1", "20"), ("4", "8", "69")]
    assert abs(int(ends[0][0]) - 55621) < 27                # the line is done with call 1 after call 2 has returned
    assert audit.describe("zephyr-uart-tx-before", 7, {**record, "wire": None}).splitlines()[-1] == \
        "  -> by the capture: no evidence, no capture"
    dead = audit.describe("zephyr-uart-tx-before", 8, {**record, "reply": None})
    assert dead.endswith("  uart_tx, 8 units, 200000 cycles after the last return\n  -> no reply")


def test_audit_shows_the_callbacks_and_the_contract(monkeypatch):
    monkeypatch.setenv("WS", "/nowhere")
    monkeypatch.setattr(audit, "places", lambda driver, quotation, name: ["uart.c:7"])
    text = audit.promises("hal-uart-tx")
    assert "  HAL_NOTE('A', HAL_UART_AbortTransmitCpltCallback, UART_HandleTypeDef)" in text
    assert "  HAL_UART_AbortTransmit_IT: reports = " in text and "      uart.c:7" in text


def test_sweep_finds_the_window_to_the_cycle():
    """The driver takes a request from 300 cycles before the line is done. The
    capture proves that for a call that also returns before the line is done:
    the call takes 100 cycles, and the end of the line is known within 27."""
    record = {"speed": 115200, "reply": None, "wire": None, "steps": [NARROW[0], NARROW[1], NARROW[3]]}
    end = SPACE + 40 + 8 * 10 * campaign.CPU / 115200       # of the first request on the line
    enters = SPACE + LENGTH + SPACE                         # the second call, counted from the gap
    first = int(end - 300 - enters) + 1
    count, found = sweep.sweep(Bench(free=300), UART, SIGNAL, record, 1, 400, 1)
    assert count == 801 and list(found) == [("said: start accepted, had to be refused",)]
    gaps = found["said: start accepted, had to be refused",]
    last = end - LENGTH - 27 - enters                       # sharp where the driver decides, not where the margin does
    assert gaps[0] == first and set(range(first, int(last) - 8)) <= set(gaps) and gaps[-1] < last + 8
    assert sweep.sweep(Bench(), UART, SIGNAL, record, 1, 400, 20) == (41, {})
    assert sweep.sweep(Bench(watch=False), UART, SIGNAL, record, 1, 20, 20)[1] == {None: [55230, 55250, 55270]}


def test_a_sweep_starts_every_round_afresh_and_judges_by_the_evidence_of_its_method():
    record = {"speed": 115200, "reply": None, "wire": None, "steps": [NARROW[0], NARROW[1], NARROW[3]]}
    windows = {}
    for source in ("reports", "model", "wire"):
        bench = Bench(free=300)
        count, found = sweep.sweep(bench, UART, SIGNAL, record, 1, 400, 20, source)
        assert bench.restarts == len(bench.rounds) == count == 41
        assert bench.observed == (count if source == "wire" else 0)
        windows[source] = tuple(found["said: start accepted, had to be refused",])
    assert len(set(windows.values())) == 3          # each evidence finds its own window


@pytest.mark.parametrize("values, step, text", [([], 1, ""), ([5], 1, "5"), ([1, 2, 3, 7, 9, 10], 1, "1-3, 7, 9-10"),
                                                ([0, 20, 60], 20, "0-20, 60")])
def test_ranges(values, step, text):
    assert sweep.ranges(values, step) == text
