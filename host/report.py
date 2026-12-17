"""Judge the logs of campaigns and print the result table (README Section 5.2).

    python -m host.report runs/<name>...

The verdicts are computed from the raw replies, so a log can be judged again.
"""

from __future__ import annotations

import argparse
import collections
import glob
import json
from dataclasses import dataclass, field

from host.campaign import CPU, METHODS, adapter_of, hangs, parse
from host.contracts import CONTRACTS
from host.method import Contract, judge

FASTER = 0.98
"""A peripheral clock may divide to a rate this much above its nominal value."""


@dataclass
class Summary:
    """Counts of one build and method over all seeds."""

    rounds: int = 0
    cases: int = 0
    hung: int = 0
    """Rounds in which a check for crashes, hangs and timeouts sees something."""
    flagged: int = 0
    """Rounds with an alarm: the oracle sees a broken promise, or there is no reply."""
    hit: int = 0
    """Cases with at least one such round."""
    promises: collections.Counter = field(default_factory=collections.Counter)
    example: dict = field(default_factory=dict)
    """Broken promises of a round -> (line number, record) of the first such round."""


def verdict(contract: Contract, record: dict) -> tuple[bool, list[str]]:
    """(the check for crashes, hangs and timeouts sees something, broken promises) of one round.

    That check is the baseline: the firmware is dead, the driver no longer works at
    the end of the round, or somebody waits in vain for the end of an accepted call.
    """
    if record["reply"] is None:
        return True, ["no reply"]
    calls, notes = parse(record["steps"], record["reply"])
    bad = judge(contract, calls, notes, CPU / record["speed"] * FASTER)
    return hangs(contract, calls, notes) or any("never reported" in promise for promise in bad), bad


def summarize(paths: list[str]) -> dict[tuple[str, str], Summary]:
    """Judge the logs and count by build and method."""
    result: dict[tuple[str, str], Summary] = {}
    for path in sorted(paths):
        with open(path, encoding="ascii") as log:
            head = json.loads(next(log))
            contract = CONTRACTS[adapter_of(head["build"])]
            summary = result.setdefault((head["build"], head["method"]), Summary())
            summary.cases += head["cases"]
            hit = set()
            for number, line in enumerate(log, 2):
                record = json.loads(line)
                hung, bad = verdict(contract, record)
                summary.rounds += 1
                summary.hung += hung
                if bad:
                    summary.flagged += 1
                    hit.add(record["case"])
                    summary.promises.update(bad)
                    summary.example.setdefault(tuple(bad), (number, record))
            summary.hit += len(hit)
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("folder", nargs="+")
    args = parser.parse_args()
    paths = [path for folder in args.folder for path in glob.glob(f"{glob.escape(folder)}/*.jsonl")]
    result = summarize(paths)
    print("| Build | Method | Rounds | Crash, hang, timeout: rounds | Oracle: rounds | Oracle: cases | Broken promises |")
    print("| --- | --- | --- | --- | --- | --- | --- |")
    for (build, method), s in sorted(result.items(), key=lambda kv: (kv[0][0], METHODS.index(kv[0][1]))):
        promises = "; ".join(f"{text} ({n})" for text, n in s.promises.most_common())
        print(f"| {build} | {method} | {s.rounds} | {s.hung} | {s.flagged} | {s.hit} of {s.cases} | {promises} |")


if __name__ == "__main__":
    main()
