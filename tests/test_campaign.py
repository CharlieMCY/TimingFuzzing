"""Tests of the campaign, its logs, the report, the audit and the sweep with a simulated target."""

import io
import json

import pytest

from host import audit, campaign, report, sweep
from host.campaign import PAUSE, hangs, parse
from host.contracts import CONTRACTS
from host.method import Start

HAL = CONTRACTS["hal-uart-tx"]


class FakeTarget:
    """A driver of the HAL kind. A stop in the last `window` cycles of a
    transfer is reported, and so is the completion. `dead` rounds get no reply."""

    def __init__(self, window=0, dead=(), deaf=False):
        self.window, self.dead, self.deaf = window, dead, deaf
        self.requests, self.restarts = [], 0

    def restart(self):
        self.restarts += 1

    def run(self, speed, settle, steps):
        self.requests.append((speed, settle, steps))
        if len(self.requests) in self.dead:
            return None
        t, end, calls, notes = 0, None, [], []
        for kind, size, gap in steps:
            t += gap
            if end is not None and end <= t:
                notes.append(("C", end))
                end = None
            if kind == 0:
                refused = end is not None or (self.deaf and size == 8 and gap >= PAUSE)
                calls += [t, t + 100, 2 if refused else 0]
                if not refused:
                    end = round(t + size * 10 * campaign.CPU / speed + 50)
            else:
                calls += [t, t + 100, 0]
                notes.append(("A", t + 50))
                if end is not None and end - t <= self.window:
                    notes.append(("C", end + 200))
                end = None
            t += 100
        if end is not None:
            notes.append(("C", end))
        text = " ".join(f"{kind} -1 -1 {when}" for kind, when in notes)
        return f"R {len(self.requests)} {len(steps)} {' '.join(map(str, calls))} 0 {len(notes)} {text}".strip()


def run(target, method="search", seed=1, cases=8, rounds=12):
    log = io.StringIO()
    campaign.campaign(target, HAL, method, seed, cases, rounds, log)
    return [json.loads(line) for line in log.getvalue().splitlines()]


def test_parse():
    calls, notes = parse([(0, 8, 0), (1, 0, 500)], "R 7 2 10 60 0 560 650 -14 0 2 D 0 8 900 A -1 -1 950")
    assert [(c.i, c.kind, c.size, c.t_in, c.t_out, c.rc) for c in calls] == [(0, 0, 8, 10, 60, 0),
                                                                           (1, 1, 0, 560, 650, -14)]
    assert [(n.kind, n.owner, n.amount, n.t) for n in notes] == [("D", 0, 8, 900), ("A", None, None, 950)]


def test_an_archived_image_is_used_when_there_is_no_build(tmp_path, monkeypatch):
    monkeypatch.setenv("OUT", str(tmp_path / "build"))
    monkeypatch.setattr(campaign, "IMAGES", str(tmp_path))
    built, archived = tmp_path / "build/hal-adc-1.13.5/zephyr/zephyr.hex", tmp_path / "hal-adc-1.13.5.hex"
    assert campaign.image_of("hal-adc-1.13.5") == str(built)
    archived.touch()
    assert campaign.image_of("hal-adc-1.13.5") == str(archived)
    built.parent.mkdir(parents=True)
    built.touch()
    assert campaign.image_of("hal-adc-1.13.5") == str(built)


def test_one_gap_varies_and_every_method_gets_the_same_cases():
    logs = {method: run(FakeTarget(), method) for method in campaign.METHODS}
    for records in logs.values():
        assert len(records) == 8 * 12
        for number in range(8):
            case = [r for r in records if r["case"] == number]
            varied = case[0]["varied"]
            assert len({tuple(tuple(s[:2]) for s in r["steps"]) for r in case}) == 1
            assert all(len({r["steps"][j][2] for r in case}) == 1
                       for j in range(len(case[0]["steps"])) if j != varied)
            assert len({r["steps"][varied][2] for r in case}) > 6
    shapes = {method: [(r["speed"], [s[:2] for s in r["steps"]]) for r in records]
              for method, records in logs.items()}
    assert all(shape == shapes["search"] for shape in shapes.values())


def test_calm_rounds_keep_the_calls_apart():
    for r in run(FakeTarget(), "calm"):
        calls, notes = parse(r["steps"], r["reply"])
        for before, after in zip(calls, calls[1:]):
            if isinstance(HAL.calls[before.kind], Start):
                assert any(before.t_in < n.t < after.t_in for n in notes)


def test_a_dead_or_deaf_driver_is_seen_by_the_hang_check():
    records = run(FakeTarget(dead=(3,)))
    assert [r["reply"] is None for r in records].index(True) == 2
    assert report.verdict(HAL, records[2]) == (True, ["no reply"])
    target = FakeTarget(deaf=True)
    records = run(target)
    assert target.restarts == len(records)
    assert all(hangs(HAL, *parse(r["steps"], r["reply"])) for r in records)
    assert not any(hangs(HAL, *parse(r["steps"], r["reply"])) for r in run(FakeTarget()))


def test_a_lost_report_is_seen_by_the_timeout_check():
    steps = [[0, 8, 0], [1, 0, 1000], [0, 8, 90000]]
    record = {"steps": steps, "speed": 921600, "reply": "R 1 3 0 100 0 1100 1200 0 91200 91300 0 0 1 C -1 -1 99000"}
    assert not hangs(HAL, *parse(steps, record["reply"]))
    assert report.verdict(HAL, record) == (True, ["end: never reported", "end: stop accepted, never reported"])


def write(path, records, build="hal-uart-tx-1.13.5", method="search"):
    head = {"build": build, "method": method, "seed": 1, "cases": 8, "rounds": 12, "image_sha256": ""}
    path.write_text("".join(json.dumps(r) + "\n" for r in [head, *records]))
    return str(path)


def test_report_counts_rounds_and_cases(tmp_path):
    good = write(tmp_path / "good.jsonl", run(FakeTarget()), build="hal-uart-tx-1.13.5.p1")
    bad = write(tmp_path / "bad.jsonl", run(FakeTarget(window=5000, dead=(3,))))
    result = report.summarize([good, bad])
    clean = result["hal-uart-tx-1.13.5.p1", "search"]
    assert (clean.rounds, clean.cases, clean.hung, clean.flagged, clean.hit) == (96, 8, 0, 0, 0)
    found = result["hal-uart-tx-1.13.5", "search"]
    assert (found.rounds, found.cases, found.hung) == (96, 8, 1)
    assert found.flagged >= found.hit >= 1
    assert set(found.promises) == {"end: reported without an open request", "no reply"}
    for number, record in found.example.values():
        assert json.loads(open(bad).read().splitlines()[number - 1]) == record


def test_audit_shows_a_round_as_a_timeline():
    record = {"steps": [[0, 8, 0], [1, 0, 8000]], "speed": 921600,
              "reply": "R 1 2 10 110 0 8110 8210 0 0 2 A -1 -1 8160 C -1 -1 8400"}
    assert audit.describe("hal-uart-tx-1.13.5", 7, record).splitlines() == [
        "hal-uart-tx-1.13.5, line 7: 921600 Hz, 86.8056 cycles per clock",
        "     cycle  call",
        "        10  1  HAL_UART_Transmit_DMA, 8 units",
        "       110  1  returns 0",
        "      6954       call 1 cannot be complete before this",
        "      8110  2  HAL_UART_AbortTransmit_IT",
        "      8160       notification A",
        "      8210  2  returns 0",
        "      8400       notification C",
        "  -> end: reported without an open request"]
    dead = audit.describe("hal-uart-tx-1.13.5", 8, {**record, "reply": None})
    assert dead.endswith("  -> no reply\n  -> the check for crashes, hangs and timeouts sees it too")


def test_audit_shows_the_callbacks_and_the_contract(monkeypatch):
    monkeypatch.setenv("WS", "/nowhere")
    monkeypatch.setattr(audit, "places", lambda driver, quotation, name: ["uart.c:7"])
    text = audit.promises("hal-uart-tx")
    assert "  HAL_NOTE('A', HAL_UART_AbortTransmitCpltCallback, UART_HandleTypeDef)" in text
    assert "  HAL_UART_AbortTransmit_IT: reports = " in text and "      uart.c:7" in text


def test_sweep_finds_the_window_to_the_cycle():
    record = {"case": 0, "varied": 1, "speed": 115200, "reply": None,
              "steps": [[0, 8, 0], [1, 0, 55000], [0, 8, 90000]]}
    end = round(8 * 10 * campaign.CPU / 115200 + 50)   # the stop comes 100 cycles after the gap starts
    count, found = sweep.sweep(FakeTarget(window=300), HAL, record, 1000, 1)
    assert count == 2001
    assert found == {("end: reported without an open request",): list(range(end - 300 - 100, end - 100))}


@pytest.mark.parametrize("values, step, text", [([], 1, ""), ([5], 1, "5"), ([1, 2, 3, 7, 9, 10], 1, "1-3, 7, 9-10"),
                                                ([0, 20, 60], 20, "0-20, 60")])
def test_ranges(values, step, text):
    assert sweep.ranges(values, step) == text
