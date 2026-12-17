"""Print a logged round as a timeline, next to the contract it broke (README Section 5.3).

    python -m host.audit <log>              one round of each kind of alarm
    python -m host.audit <log> <line>       this round
"""

from __future__ import annotations

import argparse
import json
import linecache

from host.campaign import CPU, adapter_of, parse
from host.contracts import CONTRACTS, adapter, answer_of, places
from host.method import Start
from host.report import summarize, verdict


def timeline(contract, names: list[str], record: dict) -> list[str]:
    """The calls, returns and notifications in the order of time."""
    calls, notes = parse(record["steps"], record["reply"])
    events = [(n.t, f"     notification {n.kind}" + (f" for call {n.owner + 1}" if n.owner is not None else "")
               + (f", {n.amount} units" if n.amount is not None else "")) for n in notes]
    for c in calls:
        start = isinstance(contract.calls[c.kind], Start)
        events.append((c.t_in, f"{c.i + 1}  {names[c.kind]}" + (f", {c.size} units" if start else "")))
        events.append((c.t_out, f"{c.i + 1}  returns {c.rc}"))
        if start and c.rc == contract.calls[c.kind].ok:
            events.append((c.t_in + round(contract.duration(c.size) * CPU / record["speed"]),
                           f"     call {c.i + 1} cannot be complete before this"))
    return [f"{when:10}  {event}" for when, event in sorted(events, key=lambda event: event[0])]


def describe(build: str, line: int, record: dict) -> str:
    """The round and what is wrong with it."""
    contract = CONTRACTS[adapter_of(build)]
    names = [call["name"] for call in answer_of(adapter_of(build))["calls"]]
    hung, bad = verdict(contract, record)
    text = [f"{build}, line {line}: {record['speed']} Hz, {CPU / record['speed']:g} cycles per clock"]
    if record["reply"] is None:
        text += [f"  {names[kind]}, {size} units, {gap} cycles after the last return"
                 for kind, size, gap in record["steps"]]
    else:
        text += ["     cycle  call", *timeline(contract, names, record)]
    text += [f"  -> {promise}" for promise in bad or ["no broken promise"]]
    if hung:
        text.append("  -> the check for crashes, hangs and timeouts sees it too")
    return "\n".join(text)


def promises(driver: str) -> str:
    """The callback behind each letter, and the contract with its quotations and where they stand."""
    answer, text = answer_of(driver), [f"firmware/target/adapters/{driver}/adapter.c"]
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
