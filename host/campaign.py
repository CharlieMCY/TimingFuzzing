"""Run the methods of the comparison on the boards (docs/method.md).

    python -m host.campaign [<driver>...] [--method random theoretical observation state full]
                            [--seed 1 2 3] [--cases 600] [--out runs/campaign]

Without a driver it runs every driver that has an image in firmware/images.

Each method has its own code below: it makes its own cases and judges its
rounds by its own evidence, and no method uses what another one found. They
share the boards, the adapter, the contract and the questions of the oracle.

    method        the next case                                   state of the hardware from
    random        random                                          what the driver says
    theoretical   random, one call placed by the computed time    the computed time of each request
    observation   random                                          the capture of the observer
    state         saved cases and mutation, calls at random times the capture
    full          saved cases and mutation, calls placed by the   the capture
                  key moments of the saved round

`random` and `theoretical` do not use the observer board. The firmware starts
again before every round. A round with a new set of broken promises is run
three more times at once, on top of the test cases.

Each driver, method and seed gives one log, <out>/<driver>.<method>.<seed>.jsonl:
a head, then one line for each round with the case, the record and the broken
promises that the method found. Finished logs are kept, so the same command
goes on after a stop.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import random
import sys
import time

from host import openocd, oracle, record
from host.contracts import DRIVERS, answer_of
from host.method import Cases, Form, computed, reading
from host.openocd import Probe
from host.serialport import Port, PortError
from host.wire import Observer

LAST = 8
"""Largest size of the last request of a round, which follows long after the others."""
RETESTS = 3
"""Rounds that repeat a round with a new set of broken promises."""
REPOSITORY = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BENCH = json.load(open(os.path.join(REPOSITORY, "configs", "bench.json"), encoding="utf-8"))
OBSERVED = {"random": False, "theoretical": False, "observation": True, "state": True, "full": True}
"""The methods that use the observer board."""


def image_of(driver: str) -> str:
    """The image of the driver in firmware/images."""
    return os.path.join(REPOSITORY, "firmware", "images", f"{driver}.hex")


class Bench:
    """The boards with the firmware of one driver."""

    def __init__(self, driver: str, observe: bool):
        self.contract = answer_of(driver)
        self.settings = BENCH["forms"][BENCH["drivers"][driver]]
        self.names = [call["call"] for call in self.contract["calls"]]
        self.image, probe = image_of(driver), Probe.from_env("TGT")
        result = openocd.flash(probe, self.image)
        if not result.ok:
            raise SystemExit(result.output)
        self.observer = Observer(os.environ["OBS"]) if observe else None
        self.port = Port(os.environ["TGT"])
        self.target = record.Target(self.port, f"{driver}-head", probe)
        self.form, self.number = Form(self.settings, self.contract, self.target.hz), 0

    def close(self) -> None:
        self.port.close()
        if self.observer is not None:
            self.observer.close()

    def play(self, case: dict, how: str, observe: bool) -> dict:
        """Start the firmware again and run one case, with one more request long
        after the others. Returns the line of the round for the log."""
        form, speed = self.form, case["speed"]
        start = form.named("start")[0]
        times = [form.time(speed, call["size"], call["data"]) for call in case["calls"] if form.calls[call["call"]] == "start"]
        used = {call["data"] for call in case["calls"]}
        last = {"call": start, "size": min(LAST, form.most), "place": "main", "masked": 0,
                "data": form.data and max(value for value in range(form.data[0], form.data[1] + 1) if value not in used),
                "gap": round(sum(times)) + self.target.hz // 2000}                # and 0.5 ms
        played = {"speed": speed, "calls": [*case["calls"], last]}
        wait = round(1.1 * max([*times, form.time(speed, last["size"], last["data"])])) + self.target.hz // 1000
        self.target.restart()
        self.number += 1
        found = record.run(self.target, self.observer if observe else None, self.number, played, self.names, wait,
                           self.settings["signal"] if observe else None, tuple(self.settings.get("clocks", (0, 0))))
        return {"by": how, "case": played, "wait": wait, "record": found}


def runs(bench: Bench, cases: int, log, make, judge, observe: bool) -> None:
    """The course of a run, the same for every method: the next case from
    `make`, its round on the boards, its verdict from `judge`, one line in the
    log. A round with a new set of broken promises is repeated at once; these
    rounds come on top of the cases."""
    again: list[dict] = []
    alarms: set[tuple] = set()
    made = 0
    while made < cases or again:
        case, how = (again.pop(), "retest") if again else make()
        made += how != "retest"
        line = bench.play(case, how, observe)
        bad, new = judge(case, line["record"], how)
        log.write(json.dumps({**line, "broken": bad, "new": new}) + "\n")
        if bad and how != "retest" and tuple(bad) not in alarms:
            alarms.add(tuple(bad))
            again = [case] * RETESTS


def cases_of(bench: Bench, seed: int, kept: bool, aimed: bool) -> Cases:
    """The maker of test cases. Its random numbers depend on the seed only, so
    with the same seed all methods begin with the same cases, and those without
    saved cases and without placed calls go on with the same random ones."""
    return Cases(random.Random(f"cases {seed}"), bench.form, kept, aimed)


def judged(bench: Bench, cases: Cases, evidence):
    """The judge of a method. `evidence`: for a record, the record as the
    method sees the hardware in it and whether question 1 is asked, or None if
    the round gives the method no evidence. The judge returns the broken
    promises of the round, None without evidence, and how many state
    combinations and sets of broken promises the round is the first to show."""
    def judge(case: dict, found: dict, how: str) -> tuple[list[str] | None, int]:
        if found["calls"] is None or found["lost"]:
            return oracle.judge(found, bench.contract), 0
        seen = evidence(found)
        if seen is None:
            return None, 0
        bad = oracle.judge(seen[0], bench.contract, seen[1])
        return bad, 0 if how == "retest" else cases.seen(case, found, reading(seen[0], bench.contract), bad)
    return judge


# ---- the methods -------------------------------------------------------------

def random_test(bench: Bench, seed: int, cases: int, log) -> None:
    """Random cases, judged by what the driver says: the record without `wire`."""
    maker = cases_of(bench, seed, kept=False, aimed=False)
    runs(bench, cases, log, maker.next, judged(bench, maker, lambda found: ({**found, "wire": None}, False)), observe=False)


def theoretical_test(bench: Bench, seed: int, cases: int, log) -> None:
    """Random cases with one call placed next to a computed key moment, judged
    with the computed data in the place of `wire`; question 1 is not asked."""
    maker = cases_of(bench, seed, kept=False, aimed=True)
    runs(bench, cases, log, maker.next,
         judged(bench, maker, lambda found: ({**found, "wire": computed(found, bench.contract, bench.form)}, False)), observe=False)


def observed(found: dict):
    """The record of a round that the observer has captured; None if its capture cannot be read."""
    return None if found["wire"] is None else (found, True)


def observation_test(bench: Bench, seed: int, cases: int, log) -> None:
    """The random cases of `random_test`, judged with `wire` of the record."""
    maker = cases_of(bench, seed, kept=False, aimed=False)
    runs(bench, cases, log, maker.next, judged(bench, maker, observed), observe=True)


def state_test(bench: Bench, seed: int, cases: int, log) -> None:
    """Saved cases and mutation, calls at random times, judged with `wire`."""
    maker = cases_of(bench, seed, kept=True, aimed=False)
    runs(bench, cases, log, maker.next, judged(bench, maker, observed), observe=True)


def full_test(bench: Bench, seed: int, cases: int, log) -> None:
    """Saved cases and mutation, calls placed next to the key moments of the
    saved round, computed ones where a case differs from it, judged with `wire`."""
    maker = cases_of(bench, seed, kept=True, aimed=True)
    runs(bench, cases, log, maker.next, judged(bench, maker, observed), observe=True)


METHODS = {"random": random_test, "theoretical": theoretical_test, "observation": observation_test,
           "state": state_test, "full": full_test}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("driver", nargs="*", help="default: every driver with an image in firmware/images")
    parser.add_argument("--method", nargs="+", choices=METHODS, default=list(METHODS))
    parser.add_argument("--seed", nargs="+", type=int, default=[1])
    parser.add_argument("--cases", type=int, default=600, help="test cases for each driver, method and seed")
    parser.add_argument("--out", default="runs/campaign")
    args = parser.parse_args()
    for driver in args.driver:
        if driver not in DRIVERS or not os.path.exists(image_of(driver)):
            parser.error(f"{driver}: no driver with an image in firmware/images")
    os.makedirs(args.out, exist_ok=True)
    for driver in args.driver or [driver for driver in DRIVERS if os.path.exists(image_of(driver))]:
        todo = [(seed, method, path) for seed in args.seed for method in args.method
                if not os.path.exists(path := f"{args.out}/{driver}.{method}.{seed}.jsonl")]
        if not todo:
            continue
        bench = Bench(driver, any(OBSERVED[method] for _, method, _ in todo))
        try:
            with open(bench.image, "rb") as image:
                digest = hashlib.sha256(image.read()).hexdigest()
            for seed, method, path in todo:
                begin = time.monotonic()
                with open(path + ".part", "w", encoding="ascii") as log:
                    log.write(json.dumps({"driver": driver, "method": method, "seed": seed, "cases": args.cases,
                                          "image_sha256": digest, "observer": OBSERVED[method]}) + "\n")
                    METHODS[method](bench, seed, args.cases, log)
                os.rename(path + ".part", path)
                print(f"{path}: {args.cases} cases in {time.monotonic() - begin:.0f} s", flush=True)
        finally:
            bench.close()


if __name__ == "__main__":
    try:
        main()
    except PortError as error:
        sys.exit(f"stopped: {error}\nStart the same command again to go on.")
