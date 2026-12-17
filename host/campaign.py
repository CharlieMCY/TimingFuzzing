"""Run test cases on the target board and log every round (README Section 4).

    python -m host.campaign <build>... [--method search random calm] [--seed 1 2 3] [--out runs/<name>]

Methods: `search` is the method of docs/method.md. For comparison, `random`
tries any moment, `order` and `took` use one of its two signs. `calm` keeps all
calls far apart: an alarm there is a fault of the adapter or the contract.

Each combination of build, method and seed gives one log. Finished logs are
kept, so the same command continues after a stop.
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
from host.method import SIGNS, Call, Contract, Note, Search, Start, new_case, outcome
from host.openocd import Probe
from host.protocol import Board, BoardError
from host.serialport import Port, PortError, PortStuck

CPU = 80_000_000
"""CPU clock of the target in Hz; all times of a round are its cycles."""
LAST = 8
"""Size of the last request of a round, which shows whether the driver still works."""
PAUSE = CPU // 2000
"""0.5 ms: more than any driver needs after a transfer."""
METHODS = [*SIGNS, "calm"]
IMAGES = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "firmware", "images")
"""The images used for the results."""


def adapter_of(build: str) -> str:
    """`hal-spi-tx` for the build `hal-spi-tx-1.13.5`."""
    return build.rsplit("-", 1)[0]


def image_of(build: str) -> str:
    """The image of a build in $OUT, or the archived image if there is no such build."""
    built = os.path.join(os.environ.get("OUT", "build"), build, "zephyr", "zephyr.hex")
    archived = os.path.join(IMAGES, build + ".hex")
    return archived if os.path.exists(archived) and not os.path.exists(built) else built


def parse(steps, reply: str) -> tuple[list[Call], list[Note]]:
    """Read the R line of a round. `steps`: (call, size, gap) of its request."""
    fields = reply.split()[3:]
    calls = [Call(i, kind, size, *(int(v) for v in fields[3 * i:3 * i + 3]))
             for i, (kind, size, _) in enumerate(steps)]
    fields = fields[3 * len(steps) + 1:]
    notes = []
    for i in range(int(fields[0])):
        kind, owner, amount, t = fields[1 + 4 * i:5 + 4 * i]
        notes.append(Note(kind, None if owner == "-1" else int(owner),
                          None if amount == "-1" else int(amount), int(t)))
    return calls, notes


def hangs(contract: Contract, calls: list[Call], notes: list[Note]) -> bool:
    """What a check for crashes and hangs sees: the last request, long after the
    others, is refused or gets no notification."""
    last = calls[-1]
    return last.rc != contract.calls[last.kind].ok or not any(n.t > last.t_in for n in notes)


class Target:
    """The target board with one build."""

    def __init__(self, build: str):
        self.build = build
        self.image = image_of(build)
        self.probe = Probe.from_env("TGT")
        self.port = Port(os.environ["TGT"])
        self.board = Board(self.port)
        self.round_id = 0

    def __enter__(self) -> Target:
        result = openocd.flash(self.probe, self.image)
        if not result.ok:
            self.port.close()
            raise SystemExit(result.output)
        self.sync()
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.port.close()

    def sync(self) -> None:
        """Wait for the build after a reset."""
        time.sleep(0.2)
        self.port.cancel_line()
        self.board.request("PING", rf"T 1 {re.escape(self.build)} {CPU}", retries=3)

    def restart(self) -> None:
        """Restart the firmware, so that a broken driver starts again."""
        self.board.request("RESET", "OK")
        self.sync()

    def run(self, speed: int, settle: int, steps) -> str | None:
        """Run one round and return its R line, or None if the firmware died."""
        self.round_id += 1
        request = f"RUN {self.round_id} {speed} {settle} " + ",".join(f"{c}:{n}:{g}" for c, n, g in steps)
        for _ in range(3):
            try:
                return self.board.request(request, rf"R {self.round_id} .*", timeout=3.0)[0]
            except PortStuck:
                raise
            except BoardError as error:         # a damaged request
                if error.reason != "RX_ERROR":
                    raise
            except PortError:                   # a lost reply, or a dead firmware
                try:
                    self.board.request("PING", r"T 1 .*", retries=2)
                except PortStuck:
                    raise
                except (PortError, BoardError):
                    break
        result = openocd.reset(self.probe)
        if not result.ok:
            raise SystemExit(result.output)
        self.sync()
        return None


def campaign(target, contract: Contract, method: str, seed: int, cases: int, rounds: int, log) -> None:
    """Run `cases` random cases; in the rounds of a case only one gap changes.

    The cases depend on the seed only, so every method gets the same ones.
    """
    for number in range(cases):
        rng = random.Random(f"case {seed} {number}")
        speed, calls = new_case(rng, contract)
        clock = CPU / speed
        high = 1.25 * clock * contract.duration(max([size for _, size in calls] + [1]))
        apart = high + PAUSE if method == "calm" else 0
        gaps = [0] + [rng.uniform(0, high) for _ in calls[1:]]
        varied = rng.randrange(1, len(calls))
        first = next(i for i, call in enumerate(contract.calls) if isinstance(call, Start))
        last = min(LAST, contract.calls[first].most)
        busy = clock * sum(contract.duration(size) for kind, size in calls
                           if isinstance(contract.calls[kind], Start))
        settle = round((busy + clock * contract.duration(last)) / CPU * 1.1e6) + 1000
        search = Search(random.Random(f"{method} {seed} {number}"), high, SIGNS.get(method, ()))
        for i in range(rounds):
            gaps[varied] = search.choose(i)
            steps = [(kind, size, round(gap + apart) if j else 0)
                     for j, ((kind, size), gap) in enumerate(zip(calls, gaps))]
            steps.append((first, last, round(busy) + PAUSE))
            reply = target.run(speed, settle, steps)
            log.write(json.dumps({"case": number, "varied": varied, "speed": speed,
                                  "steps": steps, "reply": reply}) + "\n")
            if reply is not None:
                done, notes = parse(steps, reply)
                search.seen(gaps[varied], outcome(done, notes))
                if hangs(contract, done, notes):
                    target.restart()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("build", nargs="+", help="name of a build, for example hal-spi-tx-1.13.5")
    parser.add_argument("--method", nargs="+", choices=METHODS, default=["search"])
    parser.add_argument("--seed", nargs="+", type=int, default=[1])
    parser.add_argument("--cases", type=int, default=120)
    parser.add_argument("--rounds", type=int, default=60, help="rounds per case")
    parser.add_argument("--out", default="runs/campaign")
    args = parser.parse_args()
    for build in args.build:
        if adapter_of(build) not in CONTRACTS:
            parser.error(f"{build}: no contract for {adapter_of(build)} in contracts")
    os.makedirs(args.out, exist_ok=True)
    for build in args.build:
        todo = [(seed, method, path) for seed in args.seed for method in args.method
                if not os.path.exists(path := f"{args.out}/{build}.{method}.{seed}.jsonl")]
        if not todo:
            continue
        with Target(build) as target:
            with open(target.image, "rb") as image:
                digest = hashlib.sha256(image.read()).hexdigest()
            for seed, method, path in todo:
                start = time.monotonic()
                with open(path + ".part", "w", encoding="ascii") as log:
                    log.write(json.dumps({"build": build, "method": method, "seed": seed,
                                          "cases": args.cases, "rounds": args.rounds, "image_sha256": digest}) + "\n")
                    campaign(target, CONTRACTS[adapter_of(build)], method, seed, args.cases, args.rounds, log)
                os.rename(path + ".part", path)
                print(f"{path}: {args.cases * args.rounds} rounds in {time.monotonic() - start:.0f} s", flush=True)


if __name__ == "__main__":
    try:
        main()
    except PortError as exc:
        sys.exit(f"stopped: {exc}\nStart the same command again to continue.")
