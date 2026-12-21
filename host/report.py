"""Compare the methods by the capture of the observer and print the result
tables (README Section 5.2).

    python -m host.report runs/<name>...

Each method judges a round with its own evidence. The report judges every round
again with the capture, which no method can influence, and counts against it:

    false     alarms of the method in rounds without a problem in the capture
    missed    rounds with a problem in the capture and no alarm of the method
    states    state combinations the method reached, out of all that any method
              reached on the build
    first     rounds until the first alarm of the method that the capture confirms,
              for any broken promise and for each one

A round without a usable capture cannot be compared and is counted apart. All
verdicts are computed from the raw log, so a log can be judged again.
"""

from __future__ import annotations

import argparse
import collections
import glob
import json
from dataclasses import dataclass, field

from host.campaign import METHODS, adapter_of
from host.contracts import CONTRACTS
from host.method import Contract
from host.rounds import Seen, signal_of
from host.wire import problem


@dataclass
class Summary:
    """Counts of one build and method over all seeds."""

    rounds: int = 0
    blind: collections.Counter = field(default_factory=collections.Counter)
    """Rounds without a usable capture, by reason. They are in no other count."""
    alarms: int = 0
    """Rounds with an alarm of the method."""
    false: int = 0
    problems: int = 0
    """Rounds with a problem in the capture."""
    missed: int = 0
    states: set = field(default_factory=set)
    first: list = field(default_factory=list)
    """For each log the number of its first confirmed alarm, None without one."""
    retests: int = 0
    repeats: int = 0
    """Retests in which the method raised an alarm again."""
    found: collections.Counter = field(default_factory=collections.Counter)
    """Broken promise -> rounds in which the method and the capture both show it."""
    unreal: collections.Counter = field(default_factory=collections.Counter)
    """... in which only the method shows it."""
    unseen: collections.Counter = field(default_factory=collections.Counter)
    """... in which only the capture shows it."""
    example: dict = field(default_factory=dict)
    """(promises by the method, promises by the capture) -> (line number, record) of the first such round."""
    firsts: list = field(default_factory=list)
    """For each log: broken promise -> number of the first round in which the method and the capture both show it."""


def compare(contract: Contract, signal: dict | None, record: dict, source: str):
    """One round: (broken promises by the method's evidence, broken promises by
    the capture, state combinations by the capture, reason for no capture).
    The promises by the capture are None when it is not usable."""
    if record["reply"] is None:
        return ["no reply"], ["no reply"], set(), None
    seen = Seen(contract, signal, record)
    if seen.trouble is not None:
        return (None if source == "wire" else seen.judge(source)), None, set(), seen.trouble
    real = seen.judge("wire")
    return (real if source == "wire" else seen.judge(source)), real, set(seen.combinations("wire")), None


def summarize(paths: list[str]) -> dict[tuple[str, str], Summary]:
    """Judge the logs and count by build and method."""
    result: dict[tuple[str, str], Summary] = {}
    for path in sorted(paths):
        with open(path, encoding="ascii") as log:
            head = json.loads(next(log))
            driver = adapter_of(head["build"])
            summary = result.setdefault((head["build"], head["method"]), Summary())
            first, firsts = None, {}
            for number, line in enumerate(log, 2):
                record = json.loads(line)
                own, real, states, trouble = compare(CONTRACTS[driver], signal_of(driver), record,
                                                     METHODS[head["method"]][0])
                summary.rounds += 1
                if real is None:
                    summary.blind[problem(trouble)] += 1
                    continue
                summary.alarms += bool(own)
                summary.problems += bool(real)
                summary.false += bool(own) and not real
                summary.missed += bool(real) and not own
                summary.states |= states
                if own and real and first is None:
                    first = number - 1
                if record.get("by") == "retest":
                    summary.retests += 1
                    summary.repeats += bool(own)
                for promise in set(own) | set(real):
                    (summary.found if promise in own and promise in real else
                     summary.unreal if promise in own else summary.unseen)[promise] += 1
                    if promise in own and promise in real:
                        firsts.setdefault(promise, number - 1)
                if own or real:
                    summary.example.setdefault((tuple(own), tuple(real)), (number, record))
            summary.first.append(first)
            summary.firsts.append(firsts)
    return result


def share(part: int, whole: int) -> str:
    return f"{part} ({100 * part / whole:.0f} %)" if whole else str(part)


def rounds_to(numbers: list) -> str:
    return ", ".join("-" if number is None else str(number) for number in numbers)


def tables(result: dict[tuple[str, str], Summary]) -> list[str]:
    """The comparison, the broken promises behind its numbers, and the rounds
    that each method needed for each of them."""
    reached: dict[str, set] = collections.defaultdict(set)
    for (build, _), s in result.items():
        reached[build] |= s.states
    rows = sorted(result.items(), key=lambda kv: (kv[0][0], list(METHODS).index(kv[0][1])))
    text = ["| Build | Method | Rounds | No capture | Alarms | False | Problems | Missed | States | First | Retests |",
            "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for (build, method), s in rows:
        text.append(f"| {build} | {method} | {s.rounds} | {sum(s.blind.values())} | {s.alarms} "
                    f"| {share(s.false, s.alarms)} | {s.problems} | {share(s.missed, s.problems)} "
                    f"| {len(s.states)} of {len(reached[build])} | {rounds_to(s.first)} | {s.repeats} of {s.retests} |")
    text += ["", "| Build | Method | Reported and in the capture | Reported, not in the capture | In the capture, not reported |",
             "| --- | --- | --- | --- | --- |"]
    for (build, method), s in rows:
        lists = ["; ".join(f"{promise} ({n})" for promise, n in counter.most_common())
                 for counter in (s.found, s.unreal, s.unseen)]
        text.append(f"| {build} | {method} | {' | '.join(lists)} |")
    methods = [method for method in METHODS if any(key[1] == method for key in result)]
    text += ["", "| Build | Broken promise, first round | " + " | ".join(methods) + " |",
             "| --- | --- |" + " --- |" * len(methods)]
    for build in sorted(reached):
        mine = {method: result[build, method] for method in methods if (build, method) in result}
        for promise in sorted({promise for s in mine.values() for firsts in s.firsts for promise in firsts}):
            cells = [rounds_to([firsts.get(promise) for firsts in mine[method].firsts]) if method in mine else ""
                     for method in methods]
            text.append(f"| {build} | {promise} | " + " | ".join(cells) + " |")
    for (build, method), s in rows:
        if s.blind:
            text += ["", f"{build}, {method}, no capture: " + "; ".join(f"{why} ({n})" for why, n in s.blind.most_common())]
    return text


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("folder", nargs="+")
    args = parser.parse_args()
    paths = [path for folder in args.folder for path in glob.glob(f"{glob.escape(folder)}/*.jsonl")]
    print("\n".join(tables(summarize(paths))))


if __name__ == "__main__":
    main()
