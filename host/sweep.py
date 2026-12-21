"""Repeat a logged round with the gap before one call moved in steps of one CPU cycle.

    python -m host.sweep <log> <line> [--call 2] [--build <other build>] [--span 200] [--step 1]

README Section 5.3. Every round is judged by the capture of the observer. A
problem of the driver shows at the same gaps every time. With --build the same
rounds run on another build, for example one with a corrected driver.
"""

from __future__ import annotations

import argparse
import collections
import json
import linecache

from host.campaign import Target, adapter_of
from host.contracts import CONTRACTS
from host.method import Start, timed
from host.rounds import CPU, hangs, parse, signal_of, verdict


def ranges(values: list[int], step: int) -> str:
    """`100-104, 110` for 100, 101, 102, 103, 104, 110."""
    parts: list[list[int]] = []
    for value in values:
        if parts and value - parts[-1][1] == step:
            parts[-1][1] = value
        else:
            parts.append([value, value])
    return ", ".join(str(a) if a == b else f"{a}-{b}" for a, b in parts)


def sweep(target, contract, signal, record: dict, moved: int, span: int, step: int):
    """Run the rounds. `moved`: index of the call whose gap changes. Return
    (number of rounds, verdict -> gaps); the verdict None: no usable capture."""
    steps = [tuple(s) for s in record["steps"]]
    clocks = sum(contract.duration(s[1]) for s in steps if isinstance(contract.calls[s[0]], Start))
    settle = round(clocks / record["speed"] * 1.1e6) + 1000
    gaps = range(max(0, steps[moved][2] - span), steps[moved][2] + span + 1, step)
    found, original = collections.defaultdict(list), steps[moved]
    for gap in gaps:
        steps[moved] = timed(original, gap)
        reply, capture = target.run(record["speed"], settle, steps)
        again = {**record, "steps": steps, "reply": reply, "wire": capture}
        bad = verdict(contract, signal, again, "wire")
        if bad != [] or hangs(contract, *parse(steps, reply)):
            target.restart()
        if bad != []:
            found[None if bad is None else tuple(bad)].append(gap)
    return len(gaps), found


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("log")
    parser.add_argument("line", type=int, help="line number in the log, as host.audit prints it")
    parser.add_argument("--call", type=int, help="number of the call whose gap moves, by default the last but one")
    parser.add_argument("--build")
    parser.add_argument("--span", type=int, default=200, help="cycles to each side")
    parser.add_argument("--step", type=int, default=1)
    args = parser.parse_args()
    build = args.build or json.loads(linecache.getline(args.log, 1))["build"]
    record = json.loads(linecache.getline(args.log, args.line))
    moved = (args.call or len(record["steps"]) - 1) - 1
    if not 1 <= moved < len(record["steps"]):
        parser.error(f"--call: the round has calls 2 to {len(record['steps'])} with a gap")
    driver = adapter_of(build)
    with Target(build) as target:
        count, found = sweep(target, CONTRACTS[driver], signal_of(driver), record, moved, args.span, args.step)
    print(f"{build}, {record['speed']} Hz, steps {record['steps']}, gap of call {moved + 1}: "
          f"{count} rounds at {CPU // 1_000_000} MHz, {sum(len(gaps) for bad, gaps in found.items() if bad)} with a problem")
    for bad, gaps in found.items():
        print(f"  {'; '.join(bad) if bad else 'no usable capture'}: gaps {ranges(gaps, args.step)}")


if __name__ == "__main__":
    main()
