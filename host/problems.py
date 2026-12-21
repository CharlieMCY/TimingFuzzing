"""What the logs show, and what of it only the capture shows (README Section 5.2).

    python -m host.problems runs/<name>...

Every round is judged twice: by the capture of the observer, and by the software
alone, which takes a request to occupy the device until the driver reports its
end. The difference is what the observer adds:

    hidden    the capture shows a broken promise, the software alone shows none
    refuted   the software alone shows a broken promise, the capture shows none
"""

from __future__ import annotations

import argparse
import collections
import glob
import json
from dataclasses import dataclass, field

from host.campaign import adapter_of
from host.contracts import CONTRACTS
from host.rounds import Seen, hangs, signal_of


@dataclass
class Kind:
    """One set of broken promises, as the capture shows them in a round."""

    rounds: int = 0
    hidden: int = 0
    case: int = 0
    """Number of the first case that showed it."""
    where: str = ""
    """The shortest case that showed it: log, line, clock rate and calls."""
    calls: int = 0


@dataclass
class Found:
    """The counts of one build over its logs."""

    cases: int = 0
    blind: int = 0
    """Rounds without a usable capture. They are in no other count."""
    dead: int = 0
    """Rounds without a reply, and rounds after which the driver no longer worked."""
    problems: int = 0
    hidden: int = 0
    refuted: int = 0
    states: set = field(default_factory=set)
    kinds: dict[tuple[str, ...], Kind] = field(default_factory=lambda: collections.defaultdict(Kind))


def look(paths: list[str]) -> dict[str, Found]:
    """Judge the rounds of the logs: build -> counts."""
    result: dict[str, Found] = {}
    for path in sorted(paths):
        with open(path, encoding="ascii") as log:
            build = json.loads(next(log))["build"]
            contract, signal = CONTRACTS[adapter_of(build)], signal_of(adapter_of(build))
            found, number = result.setdefault(build, Found()), 0
            for line, text in enumerate(log, 2):
                record = json.loads(text)
                number += record["by"] != "retest"
                found.cases += record["by"] != "retest"
                if record["reply"] is None:
                    found.dead += 1
                    real, alone = ["no reply"], ["no reply"]
                else:
                    seen = Seen(contract, signal, record)
                    found.dead += hangs(contract, seen.calls, seen.notes)
                    if seen.trouble is not None:
                        found.blind += 1
                        continue
                    real, alone = seen.judge("wire"), seen.judge("reports")
                    found.states |= seen.combinations("wire")
                found.problems += bool(real)
                found.hidden += bool(real) and not alone
                found.refuted += bool(alone) and not real
                if real:
                    kind = found.kinds[tuple(real)]
                    kind.case = kind.case or number
                    kind.rounds += 1
                    kind.hidden += not alone
                    if not kind.calls or len(record["steps"]) < kind.calls:
                        kind.calls = len(record["steps"])
                        steps = ",".join(":".join(map(str, step)) for step in record["steps"])
                        kind.where = f"{path}:{line}, {record['speed']} Hz, {steps}"
    return result


def tables(result: dict[str, Found]) -> list[str]:
    text = ["| Build | Cases | States | Problems | Hidden | Refuted | Driver dead | No capture |",
            "| --- | --- | --- | --- | --- | --- | --- | --- |"]
    for build, f in sorted(result.items()):
        text.append(f"| {build} | {f.cases} | {len(f.states)} | {f.problems} | {f.hidden} | {f.refuted} | {f.dead} | {f.blind} |")
    text += ["", "| Build | Broken promises | Rounds | Hidden | First case | Shortest case |", "| --- | --- | --- | --- | --- | --- |"]
    for build, f in sorted(result.items()):
        for broken, kind in sorted(f.kinds.items(), key=lambda item: -item[1].rounds):
            text.append(f"| {build} | {'; '.join(broken)} | {kind.rounds} | {kind.hidden} | {kind.case} | {kind.where} |")
    return text


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("folder", nargs="+")
    args = parser.parse_args()
    print("\n".join(tables(look([path for folder in args.folder for path in glob.glob(f"{glob.escape(folder)}/*.jsonl")]))))


if __name__ == "__main__":
    main()
