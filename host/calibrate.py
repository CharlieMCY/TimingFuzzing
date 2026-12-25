"""Calibration of the alignment of the two boards (docs/alignment.md).

    python -m host.calibrate measure <file> [--rounds N] [--build none-head]    flash the build, record rounds into <file>
    python -m host.calibrate report <file>...                                   the bounds that the recorded rounds give

The target runs its firmware with the adapter `none`, which has no driver: a
call only takes some time. A round has nine calls at gaps as between the calls
of a test. The target reads its cycle counter just before and just after each
edge of the marker, and the observer captures the edges. A line of <file> is
one round: the readings of the target and the capture of the observer.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import random
import sys

from host import openocd
from host.openocd import Probe
from host.protocol import Board
from host.serialport import Port
from host.wire import MARKER, Observer, edges

CALLS = 9
GAP, GAP_OCTAVES = 1000, 13
"""Cycles between a return and the next entry: 12.5 us to 102 ms, each octave as likely as the others."""
SIZE_OCTAVES = 8
"""A call of the adapter `none` takes 64 cycles for each unit of its size: 0.8 us to 0.2 ms."""


def draw(rng: random.Random, least: int, octaves: int) -> int:
    low = least << rng.randrange(octaves)
    return low + rng.randrange(low)


def measure(path: str, rounds: int, build: str) -> None:
    result = openocd.flash(Probe.from_env("TGT"), os.path.join(os.environ["OUT"], build, "image.hex"))
    if not result.ok:
        raise SystemExit(result.output)
    observer = Observer(os.environ["OBS"])
    port = Port(os.environ["TGT"])
    target = Board(port, 10.0)
    try:
        port.cancel_line()
        hz = int(target.request("PING", rf"T 1 {build} (\d+)", retries=20, timeout=0.5)[1])
        with open(path, "a", encoding="ascii") as log:
            for n in range(1, rounds + 1):
                rng = random.Random(n)
                steps = ",".join(f"0:{draw(rng, 1, SIZE_OCTAVES)}:{draw(rng, GAP, GAP_OCTAVES)}" for _ in range(CALLS))
                observer.arm(n, {MARKER: 0})
                reply = target.request(f"RUN {n} {steps}", rf"R {n} {CALLS}((?: -?\d+)+)")
                numbers = [int(word) for word in reply[1].split()]
                assert len(numbers) == 5 * CALLS and not any(numbers[4::5]), reply[0]
                first = [numbers[k] for call in range(CALLS) for k in (5 * call, 5 * call + 2)]
                between = [numbers[k] for call in range(CALLS) for k in (5 * call + 1, 5 * call + 3)]
                log.write(json.dumps({"hz": hz, "first": first, "between": between,
                                      "capture": observer.read(n, [MARKER])}) + "\n")
                if n % 200 == 0:
                    print(f"{n} rounds", flush=True)
    finally:
        port.close()
        observer.close()


def points_of(round: dict) -> tuple[list[int], list[float], list[float]]:
    """The points of a round: the tick of the observer, the cycle of the target
    and the bound of that cycle, for each edge of the marker."""
    level, ticks = edges(round["capture"]["channels"][MARKER - 1])
    if level != 0 or len(ticks) != len(round["first"]):
        raise ValueError(f"{len(ticks)} edges of the marker for {len(round['first'])} edges of the target")
    return ticks, [r + d / 2 for r, d in zip(round["first"], round["between"])], [d / 2 for d in round["between"]]


def table(found: list[tuple[float, float, float]]) -> float:
    """Prints what the points of one kind show and returns the ratio that puts all of them inside the margin."""
    print("distance to the nearest point used      points   largest difference   as a part of the distance   outside the bounds without the ratio")
    low = 10 ** math.floor(math.log10(min(d for d, _, _ in found)))
    while low <= max(d for d, _, _ in found):
        row = [(d, off, allowed) for d, off, allowed in found if low <= d < 10 * low]
        if row:
            print(f"{low:>12,} to {10 * low:>12,} cycles {len(row):>10} {max(off for _, off, _ in row):>14.2f} cycles"
                  f" {max(off / d for d, off, _ in row):>20.5%} {sum(off > allowed for _, off, allowed in row):>20}")
        low *= 10
    ratio = max(max(off - allowed, 0) / d for d, off, allowed in found)
    print(f"points: {len(found)}; largest difference: {max(off for _, off, _ in found):.2f} cycles; "
          f"ratio that puts every point inside the margin: {ratio:.6%}")
    return ratio


def report(paths: list[str]) -> None:
    rounds = [json.loads(line) for path in paths for line in open(path, encoding="ascii")]
    between, rates, unusable = [], [], 0
    inside, beyond = [], []
    """For each point that is computed from other points, between two of them or
    beyond the last of them: its distance to the nearest of them, how far it lies
    from where they put it, and the part of that which the bounds without the
    ratio allow, all in cycles."""
    for round in rounds:
        try:
            ticks, cycles, half = points_of(round)
        except ValueError:
            unusable += 1
            continue
        between += round["between"]
        rate = (cycles[-1] - cycles[0]) / (ticks[-1] - ticks[0])
        rates.append(rate)
        step = 1
        while 2 * step < len(ticks):                    # also from points further away, to reach long distances
            for k in range(step, len(ticks) - step):
                i, j = k - step, k + step
                part = (ticks[k] - ticks[i]) / (ticks[j] - ticks[i])
                computed = cycles[i] + part * (cycles[j] - cycles[i])
                allowed = rate + half[k] + (1 - part) * half[i] + part * half[j]
                inside.append((min(cycles[k] - cycles[i], cycles[j] - cycles[k]), abs(cycles[k] - computed), allowed))
            step *= 2
        for m in range(1, len(ticks) - 1):              # after the last of the points 0 to m, at the rate of these points
            length = cycles[m] - cycles[0]
            computed = cycles[m] + (ticks[m + 1] - ticks[m]) * length / (ticks[m] - ticks[0])
            distance = cycles[m + 1] - cycles[m]
            open_rate = (rate + half[0] + half[m]) / length     # what the first and the last point leave open in the rate
            beyond.append((distance, abs(cycles[m + 1] - computed), rate + half[m + 1] + half[m] + distance * open_rate))

    print(f"rounds: {len(rounds)}, of which {unusable} without a usable capture")
    print(f"cycles between the two readings of an edge: {min(between)} to {max(between)}")
    print(f"cycles in one tick: {min(rates):.6f} to {max(rates):.6f} over the rounds")
    print("\nA point between two other points")
    first = table(inside)
    print("\nA point after the last of the other points")
    second = table(beyond)
    print(f"\nratio: {max(first, second):.6%}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("action", choices=["measure", "report"])
    parser.add_argument("file", nargs="+")
    parser.add_argument("--rounds", type=int, default=2000)
    parser.add_argument("--build", default="none-head", help="a build of firmware/target/build.sh with the adapter none")
    args = parser.parse_args()
    if args.action == "measure":
        measure(args.file[0], args.rounds, args.build)
    else:
        report(args.file)


if __name__ == "__main__":
    sys.exit(main())
