"""Repeat a logged round with its varied gap moved in steps of one CPU cycle.

    python -m host.sweep <log> <line> [--build <other build>] [--span 200] [--step 1]

README Section 5.3. A problem of the driver shows at the same gaps every time. With --build the
same rounds run on another build, for example one with a corrected driver.
"""

from __future__ import annotations

import argparse
import collections
import json
import linecache

from host.campaign import CPU, Target, adapter_of
from host.contracts import CONTRACTS
from host.method import Start
from host.report import verdict


def ranges(values: list[int], step: int) -> str:
    """`100-104, 110` for 100, 101, 102, 103, 104, 110."""
    parts: list[list[int]] = []
    for value in values:
        if parts and value - parts[-1][1] == step:
            parts[-1][1] = value
        else:
            parts.append([value, value])
    return ", ".join(str(a) if a == b else f"{a}-{b}" for a, b in parts)


def sweep(target, contract, record: dict, span: int, step: int):
    """Run the rounds. Return (number of rounds, verdict -> gaps)."""
    steps, varied = [tuple(s) for s in record["steps"]], record["varied"]
    clocks = sum(contract.duration(size) for kind, size, _ in steps if isinstance(contract.calls[kind], Start))
    settle = round(clocks / record["speed"] * 1.1e6) + 1000
    gaps = range(max(0, steps[varied][2] - span), steps[varied][2] + span + 1, step)
    found = collections.defaultdict(list)
    for gap in gaps:
        steps[varied] = (*steps[varied][:2], gap)
        hung, bad = verdict(contract, {**record, "steps": steps,
                                       "reply": target.run(record["speed"], settle, steps)})
        if hung:
            target.restart()
        if bad:
            found[tuple(bad)].append(gap)
    return len(gaps), found


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("log")
    parser.add_argument("line", type=int, help="line number in the log, as host.audit prints it")
    parser.add_argument("--build")
    parser.add_argument("--span", type=int, default=200, help="cycles to each side")
    parser.add_argument("--step", type=int, default=1)
    args = parser.parse_args()
    build = args.build or json.loads(linecache.getline(args.log, 1))["build"]
    record = json.loads(linecache.getline(args.log, args.line))
    with Target(build) as target:
        count, found = sweep(target, CONTRACTS[adapter_of(build)], record, args.span, args.step)
    print(f"{build}, {record['speed']} Hz, steps {record['steps']}, gap {record['varied']}: "
          f"{count} rounds at {CPU // 1_000_000} MHz, {sum(map(len, found.values()))} with a problem")
    for bad, gaps in found.items():
        print(f"  {'; '.join(bad)}: gaps {ranges(gaps, args.step)}")


if __name__ == "__main__":
    main()
