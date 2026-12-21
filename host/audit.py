"""Print a logged round as a timeline of both boards, with what each source of
evidence makes of it and the contract it is judged by (README Section 5.3).

    python -m host.audit <log>              one round of each kind of alarm
    python -m host.audit <log> <line>       this round
"""

from __future__ import annotations

import argparse
import json
import linecache

from host.campaign import adapter_of
from host.contracts import CONTRACTS, adapter, adapter_file, answer_of, places
from host.method import CALLBACK, IN_CALLBACK, MAIN, MASKED, Sent, Start
from host.report import summarize
from host.rounds import CPU, SOURCES, Seen, signal_of
from host.wire import Unusable

NAMES = {"reports": "by the reports", "model": "by the model", "wire": "by the capture"}
WHERE = {MAIN: "", MASKED: ", interrupts masked", CALLBACK: ", in a callback"}


def timeline(names: list[str], seen: Seen) -> list[str]:
    """The calls, returns and notifications of the target and the data units on
    the line, in the order of time."""
    contract = seen.contract
    events = [(n.t, f"     notification {n.kind}" + (f" for call {n.owner + 1}" if n.owner is not None else "")
               + (f", {n.amount} units" if n.amount is not None else "")) for n in seen.notes]
    for c in seen.calls:
        start = isinstance(contract.calls[c.kind], Start)
        events.append((c.t_in, f"{c.i + 1}  {names[c.kind]}" + (f", {c.size} units" if start else "") + WHERE[c.place]))
        events.append((c.t_out, f"{c.i + 1}  returns {c.rc}"))
        if start and c.rc == contract.calls[c.kind].ok:
            events.append((c.t_in + contract.duration(c.size) * seen.clock,
                           f"     computed: data of call {c.i + 1} complete at the earliest"))
    runs: list[list[Sent]] = []                             # data units that follow each other in their request
    for unit in seen.line or []:
        if runs and unit.place is not None and (runs[-1][-1].owner, runs[-1][-1].place) == (unit.owner, unit.place - 1):
            runs[-1].append(unit)
        else:
            runs.append([unit])
    for run in runs:
        (first, last), whose = (run[0], run[-1]), "of no request" if run[0].owner is None else f"of call {run[0].owner + 1}"
        names = ["data unit " + ("" if unit.place is None else f"{unit.place + 1} ") + whose for unit in (first, last)]
        events.append((first.begin, f"     line: {names[0]} begins"))
        events.append((last.end, f"     line: {names[1]} ends, time within {last.margin:.0f} cycles"))
    return [f"{when:10.0f}  {event}" for when, event in sorted(events, key=lambda event: event[0])]


def describe(build: str, line: int, record: dict) -> str:
    """The round and what is wrong with it."""
    driver = adapter_of(build)
    names = [call["name"] for call in answer_of(driver)["calls"]]
    text = [f"{build}, line {line}, {record.get('by', 'case')}: {record['speed']} Hz, "
            f"{CPU / record['speed']:g} cycles per clock"]
    if record["reply"] is None:
        text += [f"  {names[kind]}, {size} units, {gap} cycles after the last " + (
                     "callback, in it" if masked == IN_CALLBACK else f"return, interrupts masked for {masked}" if masked else "return")
                 for kind, size, gap, masked in record["steps"]]
        return "\n".join(text + ["  -> no reply"])
    seen = Seen(CONTRACTS[driver], signal_of(driver), record)
    text += ["     cycle  call", *timeline(names, seen)]
    if seen.trouble is None:
        text.append(f"  {len(seen.units)} data units on the line, {sum(unit.owner is None for unit in seen.line)} of no request")
    for source in SOURCES:
        try:
            verdict = "; ".join(seen.judge(source)) or "no broken promise"
        except Unusable as error:
            verdict = f"no evidence, {error}"
        text.append(f"  -> {NAMES[source]}: {verdict}")
    return "\n".join(text)


def promises(driver: str) -> str:
    """The callback behind each letter, and the contract with its quotations and where they stand."""
    answer, text = answer_of(driver), [adapter_file(driver)]
    text += ["  " + line.strip() for line in adapter(driver).splitlines() if "HAL_NOTE(" in line or "bench_note(" in line]
    text.append(f"contracts/{driver}.json")
    for name, part in [*((call["name"], call) for call in answer["calls"]), ("", answer)]:
        for field, quotation in part["quotes"].items():
            text.append(f"  {name + ': ' if name else ''}{field} = {json.dumps(part[field])}\n"
                        f"      \"{quotation}\"\n      {', '.join(map(str, places(driver, quotation, name)))}")
    return "\n".join(text)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("log")
    parser.add_argument("line", type=int, nargs="?", help="line number in the log")
    args = parser.parse_args()
    build = json.loads(linecache.getline(args.log, 1))["build"]
    if args.line:
        rounds = [(args.line, json.loads(linecache.getline(args.log, args.line)))]
    else:
        rounds = [example for summary in summarize([args.log]).values() for example in summary.example.values()]
    for line, record in rounds:
        print(describe(build, line, record) + "\n")
    if rounds:
        print(promises(adapter_of(build)))
    else:
        print(f"{build}: no alarm")


if __name__ == "__main__":
    main()
