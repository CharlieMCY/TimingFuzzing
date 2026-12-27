"""Adapters of the drivers under test.

    python -m host.adapters prompt <driver>      the input for a language model that writes the adapter

The input is the prompt, firmware/target/adapters/prompt.md, and what it names:
the contract of the driver, its hardware (configs/bench.json), the files with
which the bench builds the adapters of the driver's framework, the interface of
the bench, the documentation of the driver, and the command that builds the
adapter (firmware/target/adapters/build.sh).
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys

from host import contracts
from host.contracts import REPO, read

TARGET = os.path.join(REPO, "firmware", "target")
BOARD = {"zephyr": os.path.join(REPO, "boards", "alientek", "pandora_stm32l496")}
"""Where a framework has files of the board outside its folder of the bench."""


def framework(driver: str) -> str:
    return driver.split("-")[0]


def hardware(driver: str) -> str:
    """What the driver uses on the board: the sentence of its form of output,
    and, if the driver has one, the sentence on the places of its calls."""
    bench = json.loads(read(os.path.join(REPO, "configs", "bench.json")))
    own = bench["places"].get(driver)
    return bench["forms"][bench["drivers"][driver]]["hardware"] + (f"\n\n{own}" if own else "")


def files(driver: str) -> list[str]:
    """The files with which the bench builds the adapters of the driver's framework."""
    folders = [os.path.join(TARGET, "stacks", framework(driver)), *([BOARD[framework(driver)]] if framework(driver) in BOARD else [])]
    return sorted(os.path.join(place, name) for folder in folders for place, _, names in os.walk(folder) for name in names)


def block(title: str, text: str, language: str = "") -> str:
    """One part of the prompt under its heading, as a code block whose fence is
    longer than every row of backticks in the text."""
    fence = "`" * max(3, 1 + max(map(len, re.findall(r"`+", text)), default=0))
    return f"\n{title}\n\n{fence}{language}\n{text.strip()}\n{fence}\n"


def language(path: str) -> str:
    return "c" if path.endswith((".c", ".h", ".inc")) else "json" if path.endswith(".json") else ""


def prompt(driver: str) -> str:
    """The whole input for the language model that writes the adapter."""
    parts = [read(os.path.join(TARGET, "adapters", "prompt.md")),
             block("# Contract", json.dumps(contracts.answer_of(driver), indent=2), "json"),
             f"\n# Hardware\n\n{hardware(driver)}\n",
             "\n# Files of the bench for this framework\n"]
    parts += [block(f"## {os.path.relpath(path, REPO)}", read(path), language(path)) for path in files(driver)]
    parts.append(block("# Interface of the bench: adapter.h", read(os.path.join(TARGET, "core", "adapter.h")), "c"))
    parts += [block(f"# Documentation: {os.path.basename(path)}", contracts.documentation(path), language(path))
              for path in contracts.sources(driver)]
    parts.append(block("# Command that builds the adapter", f"{os.path.join(TARGET, 'adapters', 'build.sh')} {driver}"))
    return "".join(parts)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("action", choices=["prompt"])
    parser.add_argument("driver", choices=list(contracts.DRIVERS))
    args = parser.parse_args()
    sys.stdout.write(prompt(args.driver))


if __name__ == "__main__":
    main()
