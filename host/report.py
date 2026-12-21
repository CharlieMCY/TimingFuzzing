"""The alarms of each method by its own evidence, and the result tables (README
Section 5.2).

    python -m host.report runs/<name>...

Every round is judged again by the evidence of its method, as its log names it:
the driver's reports, the computed timing or the capture. No method is counted
against the evidence of another one. Whether an alarm is a problem of the driver
the audit decides (README Section 5.3); the methods are compared by the problems
that it confirms.

    alarms       rounds with an alarm of the method
    states       state combinations that the method reached, as its own evidence
                 tells them: the reports alone never show data that has not begun,
                 or data still on the line after the driver told its end
    no evidence  rounds that the method cannot judge: no usable capture, or a
                 software record without all notifications
    first        for each log the number of the first round with an alarm, for
                 any broken promise and for each one
    retests      repeats of a round with an alarm in which the alarm came again

All verdicts are computed from the raw log, so a log can be judged again.
"""

from __future__ import annotations

import argparse
import collections
import glob
import json
from dataclasses import dataclass, field

from host.campaign import COMPARED, EVIDENCE, METHODS, adapter_of
from host.contracts import CONTRACTS
from host.method import Contract
from host.rounds import LOST, Seen, lost, signal_of
from host.wire import problem


@dataclass
class Summary:
    """Counts of one build and method over all seeds."""

    rounds: int = 0
    blind: collections.Counter = field(default_factory=collections.Counter)
    """Rounds without evidence of the method, by reason. They are in no other count."""
    alarms: int = 0
    """Rounds with an alarm of the method."""
    states: set = field(default_factory=set)
    """State combinations that the method reached, as its own evidence tells them."""
    first: list = field(default_factory=list)
    """For each log the number of its first round with an alarm, None without one."""
    retests: int = 0
    repeats: int = 0
    """Retests in which the method raised an alarm again."""
    kinds: collections.Counter = field(default_factory=collections.Counter)
    """Broken promise -> rounds in which the method shows it."""
    example: dict = field(default_factory=dict)
    """Broken promises of a round -> (line number, record) of the first such round."""
    firsts: list = field(default_factory=list)
    """For each log: broken promise -> number of the first round in which the method shows it."""


def judged(contract: Contract, signal: dict | None, record: dict, source: str):
    """One round by one source of evidence: (broken promises, state combinations,
    reason why there is no evidence). The promises are None when the source cannot
    judge the round."""
    if record["reply"] is None:
        return ["no reply"], set(), None
    if lost(record):
        return None, set(), LOST
    seen = Seen(contract, signal if source == "wire" else None, record)
    if source == "wire" and seen.trouble is not None:
        return None, set(), seen.trouble
    return seen.judge(source), seen.combinations(source), None


def summarize(paths: list[str]) -> dict[tuple[str, str], Summary]:
    """Judge the logs, each by the evidence of its method, and count by build and method."""
    result: dict[tuple[str, str], Summary] = {}
    for path in sorted(paths):
        with open(path, encoding="ascii") as log:
            head = json.loads(next(log))
            driver = adapter_of(head["build"])
            source = head.get("evidence", EVIDENCE[head["method"]])
            summary = result.setdefault((head["build"], head["method"]), Summary())
            first, firsts = None, {}
            for number, line in enumerate(log, 2):
                record = json.loads(line)
                own, states, why = judged(CONTRACTS[driver], signal_of(driver), record, source)
                summary.rounds += 1
                if own is None:
                    summary.blind[problem(why)] += 1
                    continue
                summary.alarms += bool(own)
                summary.states |= states
                if own and first is None:
                    first = number - 1
                if record.get("by") == "retest":
                    summary.retests += 1
                    summary.repeats += bool(own)
                for promise in own:
                    summary.kinds[promise] += 1
                    firsts.setdefault(promise, number - 1)
                if own:
                    summary.example.setdefault(tuple(own), (number, record))
            summary.first.append(first)
            summary.firsts.append(firsts)
    return result


def rounds_to(numbers: list) -> str:
    return ", ".join("-" if number is None else str(number) for number in numbers)


def tables(result: dict[tuple[str, str], Summary]) -> list[str]:
    """Each method's alarms, the broken promises behind them, and the rounds that
    each method needed for each of them."""
    order = list(METHODS)
    rows = sorted(result.items(), key=lambda kv: (kv[0][0], order.index(kv[0][1])))
    text = ["| Build | Method | Rounds | No evidence | Alarms | States | First | Retests |",
            "| --- | --- | --- | --- | --- | --- | --- | --- |"]
    for (build, method), s in rows:
        text.append(f"| {build} | {method} | {s.rounds} | {sum(s.blind.values())} | {s.alarms} | {len(s.states)} "
                    f"| {rounds_to(s.first)} | {s.repeats} of {s.retests} |")
    text += ["", "| Build | Method | Broken promises, with their rounds |", "| --- | --- | --- |"]
    for (build, method), s in rows:
        text.append(f"| {build} | {method} | " + "; ".join(f"{promise} ({n})" for promise, n in s.kinds.most_common())
                    + " |")
    methods = [method for method in COMPARED if any(key[1] == method for key in result)]
    text += ["", "| Build | Broken promise, first round | " + " | ".join(methods) + " |",
             "| --- | --- |" + " --- |" * len(methods)]
    for build in sorted({build for build, _ in result}):
        mine = {method: result[build, method] for method in methods if (build, method) in result}
        for promise in sorted({promise for s in mine.values() for firsts in s.firsts for promise in firsts}):
            cells = [rounds_to([firsts.get(promise) for firsts in mine[method].firsts]) if method in mine else ""
                     for method in methods]
            text.append(f"| {build} | {promise} | " + " | ".join(cells) + " |")
    for (build, method), s in rows:
        if s.blind:
            text += ["", f"{build}, {method}, no evidence: " + "; ".join(f"{why} ({n})" for why, n in s.blind.most_common())]
    return text


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("folder", nargs="+")
    args = parser.parse_args()
    paths = [path for folder in args.folder for path in glob.glob(f"{glob.escape(folder)}/*.jsonl")]
    print("\n".join(tables(summarize(paths))))


if __name__ == "__main__":
    main()
