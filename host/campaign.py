"""Run test cases on the bench and log every round (README Section 4).

    python -m host.campaign <build>... [--method random theoretical observation state full]
                            [--seed 1 2 3] [--rounds 20000] [--hours 1] [--out runs/<name>]

The five methods of the comparison (docs/method.md). Each has its own code below:
it makes its own cases, judges its rounds by its own evidence, repeats its own
alarms and decides its own end. No method uses what another one found. They share
the bench, the contract of the driver and the rules of the oracle.

    method        the next case                                   judged by
    random        random                                          the driver's own reports
    theoretical   random, one call placed by the computed timing  the computed timing
    observation   random                                          the capture of the observer
    state         saved by state coverage, calls at random times  the capture
    full          saved by state coverage, calls placed by the    the capture
                  key moments that the observer measured

`random` and `theoretical` do not use the observer: their rounds have no capture.
The firmware starts again before every round, so that no round depends on the
one before.

A run ends when its last --rounds cases have shown no new state combination and no
new set of broken promises, at the latest after --hours. With --hours 0 it has
exactly --rounds cases.

`calm` runs random cases with all calls far apart, but those in a callback, and
judges them by the capture: an alarm there is a fault of the adapter, the contract
or the bench, or a call that the driver cannot take in that place at all.

Each combination of build, method and seed gives one log, and beside it a list of
the cases in which the method found a broken promise. Finished logs are kept, so
the same command continues after a stop.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import random
import re
import sys
import time

from host import openocd
from host.contracts import CONTRACTS
from host.method import IN_CALLBACK, Case, Contract, Fuzzer, Start, reach
from host.openocd import Probe
from host.protocol import Board, BoardError
from host.rounds import CPU, Seen, lost, signal_of
from host.serialport import Port, PortError, PortStuck
from host.wire import Observer, Unusable, lines_of

LAST = 8
"""Size of the last request of a round, which shows whether the driver still works."""
PAUSE = CPU // 2000
"""0.5 ms: more than any driver needs after a transfer."""
GAP_MAX = 80_000_000
"""Longest gap that the target accepts, in cycles."""
RETESTS = 3
"""Runs that repeat the first round of each kind of alarm."""
EVIDENCE = {"random": "reports", "theoretical": "model", "observation": "wire", "state": "wire", "full": "wire",
            "calm": "wire"}
"""The evidence by which each method judges its rounds. Only the methods judged by
the capture use the observer."""
IMAGES = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "firmware", "images")
"""The images used for the results."""


def adapter_of(build: str) -> str:
    """`hal-spi-tx` for the build `hal-spi-tx-1.13.5`."""
    return build.rsplit("-", 1)[0]


def image_of(build: str) -> str:
    """The image of a build in $OUT, or the archived image if there is no such build.
    The build of Zephyr writes zephyr/zephyr.hex, the build of another framework image.hex."""
    folder = os.path.join(os.environ.get("OUT", "build"), build)
    built = os.path.join(folder, "zephyr", "zephyr.hex")
    if not os.path.exists(built) and os.path.exists(os.path.join(folder, "image.hex")):
        built = os.path.join(folder, "image.hex")
    archived = os.path.join(IMAGES, build + ".hex")
    return archived if os.path.exists(archived) and not os.path.exists(built) else built


class Target:
    """The target board with one build, and the observer board if it watches."""

    def __init__(self, build: str, watch: bool = True):
        self.build = build
        self.image = image_of(build)
        self.probe = Probe.from_env("TGT")
        self.port = Port(os.environ["TGT"])
        self.board = Board(self.port)
        self.round_id = 0
        self.lines = lines_of(signal_of(adapter_of(build)))
        try:
            self.observer = Observer(os.environ["OBS"]) if watch else None
        except BaseException:
            self.port.close()
            raise

    def __enter__(self) -> Target:
        result = openocd.flash(self.probe, self.image)
        if not result.ok:
            self.close()
            raise SystemExit(result.output)
        self.sync()
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()

    def close(self) -> None:
        self.port.close()
        if self.observer is not None:
            self.observer.close()

    def sync(self) -> None:
        """Wait for the build after a reset."""
        time.sleep(0.2)
        self.port.cancel_line()
        self.board.request("PING", rf"T 2 {re.escape(self.build)} {CPU}", retries=3)

    def restart(self) -> None:
        """Restart the firmware, so that a broken driver starts again. A damaged
        RESET is sent again: the firmware drops a damaged line, and a second
        restart does what one does."""
        self.board.request("RESET", "OK", retries=3)
        self.sync()

    def run(self, speed: int, settle: int, steps, observe: bool = True) -> tuple[str | None, dict | None]:
        """Run one round. Return its R line, or None if the firmware died, and
        what the observer captured during it, nothing if it is not to observe."""
        watching = observe and self.observer is not None
        self.round_id += 1
        request = f"RUN {self.round_id} {speed} {settle} " + ",".join(
            f"{call}:{size}:{gap}:{'c' if masked == IN_CALLBACK else masked}" for call, size, gap, masked in steps)
        longest = 1.0 + (settle * (1 + sum(step[3] == IN_CALLBACK for step in steps)) + sum(step[2] for step in steps) / CPU * 1e6) / 1e6
        for _ in range(5):
            if watching:
                self.observer.arm(self.round_id, self.lines)
            try:
                reply = self.board.request(request, rf"R {self.round_id} .*", timeout=longest)[0]
            except PortStuck:
                raise
            except BoardError as error:         # a damaged request
                if error.reason != "RX_ERROR":
                    raise
                continue
            except PortError:                   # a lost reply, or a dead firmware
                try:
                    self.board.request("PING", r"T 2 .*", retries=2, timeout=0.3)
                except PortStuck:
                    raise
                except (PortError, BoardError):
                    break
                continue
            return reply, self.observer.read(self.round_id, self.lines) if watching else None
        result = openocd.reset(self.probe)
        if not result.ok:
            raise SystemExit(result.output)
        self.sync()
        return None, None


# ---- what every method does with a case --------------------------------------

def play(target, contract: Contract, case: Case, how: str, observe: bool, calm: bool = False) -> dict:
    """Start the firmware again, run one case and after it one more request long
    after the others, which shows whether the driver still works. Return the
    record of the round, with a capture only if the method observes."""
    first = next(i for i, call in enumerate(contract.calls) if isinstance(call, Start))
    last = min(LAST, contract.calls[first].most)
    clock = CPU / case.speed
    busy = clock * sum(contract.duration(step[1]) for step in case.steps if isinstance(contract.calls[step[0]], Start))
    apart = reach(contract, CPU, case.speed, case.steps) + PAUSE if calm else 0
    steps = [(kind, size, min(round(gap + apart), GAP_MAX) if n and masked != IN_CALLBACK else gap,
              min(masked, PAUSE) if apart else masked) for n, (kind, size, gap, masked) in enumerate(case.steps)]
    steps.append((first, last, round(busy) + PAUSE, 0))
    settle = round((busy + clock * contract.duration(last)) / CPU * 1.1e6) + 1000
    target.restart()
    reply, capture = target.run(case.speed, settle, steps, observe)
    return {"by": how, "speed": case.speed, "steps": steps, "reply": reply, "wire": capture}


def judged_by(contract: Contract, signal: dict | None, source: str, fuzzer: Fuzzer):
    """The judge of a method: for a case and the record of its round, the broken
    promises by the method's own evidence (None: it has none for this round), and
    whether the round showed the method something new."""
    def judge(case: Case, record: dict) -> tuple[tuple | None, bool]:
        if record["reply"] is None:
            return ("no reply",), False
        if lost(record):                        # the software record is not complete
            return None, False
        seen = Seen(contract, signal if source == "wire" else None, record)
        try:
            bad = tuple(seen.judge(source))
            return bad, record["by"] != "retest" and bool(fuzzer.seen(case, seen.facts, seen.known(source), bad))
        except Unusable:                        # no evidence: the round teaches nothing
            return None, False
    return judge


def runs(target, contract: Contract, cases: int, hours: float, log, found, make, judge, observe: bool,
         calm: bool = False) -> int:
    """The course of a run, the same for every method: the next case from `make`,
    the round played and logged, its verdict from `judge`. The first round with
    each kind of alarm is repeated at once; these rounds come on top. The run ends
    when the last `cases` cases have shown nothing new or `hours` are over; without
    `hours` after `cases` cases. `found`: gets every case with an alarm, with the
    line of its round in the log. Returns the number of cases."""
    again: list[Case] = []
    alarms: set[tuple] = set()
    made = line = news = 0
    end = time.monotonic() + 3600 * hours
    while made < cases and not hours or again or made - news < cases and time.monotonic() < end:
        case, how = (again.pop(), "retest") if again else make()
        made, line = made + (how != "retest"), line + 1
        record = play(target, contract, case, how, observe, calm)
        log.write(json.dumps(record) + "\n")
        bad, new = judge(case, record)
        if new:
            news = made
        if bad and found is not None:
            found.write(json.dumps({"line": line + 1, "by": how, "speed": case.speed, "steps": record["steps"],
                                    "broken": bad}) + "\n")
        if bad and how != "retest" and bad not in alarms:
            alarms.add(bad)
            again = [case] * RETESTS
    return made


def cases_of(contract: Contract, seed: int, kept: bool, aimed: bool) -> Fuzzer:
    """The maker of test cases. Its random numbers depend on the seed only, so with
    the same seed all methods begin with the same cases, and those without saved
    cases and without placed calls go on with the same random ones."""
    return Fuzzer(random.Random(f"cases {seed}"), contract, CPU, kept, aimed)


# ---- the methods ---------------------------------------------------------------

def random_test(target, contract: Contract, signal: dict | None, seed: int, cases: int, log, found=None,
                hours: float = 0) -> int:
    """Software test: random cases, judged by the return values and callbacks
    alone; a request is in work until the driver tells its end. No observer."""
    fuzzer = cases_of(contract, seed, kept=False, aimed=False)
    return runs(target, contract, cases, hours, log, found, fuzzer.next,
                judged_by(contract, signal, EVIDENCE["random"], fuzzer), observe=False)


def theoretical_test(target, contract: Contract, signal: dict | None, seed: int, cases: int, log, found=None,
                     hours: float = 0) -> int:
    """Theoretical timing test: random cases with one call placed next to a key
    moment computed from the clock rate and the size, judged by the computed
    timing with the return values and callbacks. No observer."""
    fuzzer = cases_of(contract, seed, kept=False, aimed=True)
    return runs(target, contract, cases, hours, log, found, fuzzer.next,
                judged_by(contract, signal, EVIDENCE["theoretical"], fuzzer), observe=False)


def observation_test(target, contract: Contract, signal: dict | None, seed: int, cases: int, log, found=None,
                     hours: float = 0) -> int:
    """Hardware observation test: the same random cases as `random_test`, judged by
    the capture of the observer with the return values and callbacks."""
    fuzzer = cases_of(contract, seed, kept=False, aimed=False)
    return runs(target, contract, cases, hours, log, found, fuzzer.next,
                judged_by(contract, signal, EVIDENCE["observation"], fuzzer), observe=True)


def state_test(target, contract: Contract, signal: dict | None, seed: int, cases: int, log, found=None,
               hours: float = 0) -> int:
    """Cases saved by state coverage from the capture and mutated, calls at random
    times, judged by the capture."""
    fuzzer = cases_of(contract, seed, kept=True, aimed=False)
    return runs(target, contract, cases, hours, log, found, fuzzer.next,
                judged_by(contract, signal, EVIDENCE["state"], fuzzer), observe=True)


def full_test(target, contract: Contract, signal: dict | None, seed: int, cases: int, log, found=None,
              hours: float = 0) -> int:
    """The full method: cases saved by state coverage from the capture and mutated,
    calls placed next to the key moments that the observer measured, computed ones
    where a case differs in size or clock rate, judged by the capture."""
    fuzzer = cases_of(contract, seed, kept=True, aimed=True)
    return runs(target, contract, cases, hours, log, found, fuzzer.next,
                judged_by(contract, signal, EVIDENCE["full"], fuzzer), observe=True)


def calm_check(target, contract: Contract, signal: dict | None, seed: int, cases: int, log, found=None,
               hours: float = 0) -> int:
    """No method of the comparison: random cases with all calls far apart, but
    those in a callback, judged by the capture."""
    fuzzer = cases_of(contract, seed, kept=False, aimed=False)
    return runs(target, contract, cases, hours, log, found, fuzzer.next,
                judged_by(contract, signal, EVIDENCE["calm"], fuzzer), observe=True, calm=True)


METHODS = {"random": random_test, "theoretical": theoretical_test, "observation": observation_test,
           "state": state_test, "full": full_test, "calm": calm_check}
COMPARED = ["random", "theoretical", "observation", "state", "full"]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("build", nargs="+", help="name of a build, for example hal-uart-tx-1.13.5")
    parser.add_argument("--method", nargs="+", choices=METHODS, default=COMPARED)
    parser.add_argument("--seed", nargs="+", type=int, default=[1])
    parser.add_argument("--rounds", type=int, default=20000, help="test cases for each build, method and seed")
    parser.add_argument("--hours", type=float, default=1, help="longest time of a run that goes on because it finds something new")
    parser.add_argument("--out", default="runs/campaign")
    args = parser.parse_args()
    for build in args.build:
        driver = adapter_of(build)
        if driver not in CONTRACTS:
            parser.error(f"{build}: no contract for {driver} in contracts")
        if signal_of(driver) is None:
            parser.error(f"{build}: no signal for {driver} in contracts/drivers.json, so no method can be compared")
    watch = any(EVIDENCE[method] == "wire" for method in args.method)
    if watch and "OBS" not in os.environ:
        parser.error("the observer board is needed: set OBS (docs/observer.md)")
    os.makedirs(args.out, exist_ok=True)
    for build in args.build:
        driver = adapter_of(build)
        todo = [(seed, method, path) for seed in args.seed for method in args.method
                if not os.path.exists(path := f"{args.out}/{build}.{method}.{seed}.jsonl")]
        if not todo:
            continue
        with Target(build, watch) as target:
            with open(target.image, "rb") as image:
                digest = hashlib.sha256(image.read()).hexdigest()
            for seed, method, path in todo:
                start = time.monotonic()
                alarms = path[:-len("jsonl")] + "alarms"
                observes = EVIDENCE[method] == "wire"
                with open(path + ".part", "w", encoding="ascii") as log, open(alarms, "w", encoding="ascii") as found:
                    log.write(json.dumps({"build": build, "method": method, "seed": seed, "rounds": args.rounds,
                                          "hours": args.hours, "image_sha256": digest, "evidence": EVIDENCE[method],
                                          "observer_hz": target.observer.hz if observes else None}) + "\n")
                    made = METHODS[method](target, CONTRACTS[driver], signal_of(driver), seed, args.rounds, log, found,
                                           args.hours)
                os.rename(path + ".part", path)
                print(f"{path}: {made} cases in {time.monotonic() - start:.0f} s", flush=True)


if __name__ == "__main__":
    try:
        main()
    except PortError as exc:
        sys.exit(f"stopped: {exc}\nStart the same command again to continue.")
