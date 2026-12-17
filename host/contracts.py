"""Contracts of the drivers under test (README Section 3).

    python -m host.contracts prompt <driver>         the input for a language model
    python -m host.contracts check [<driver>...]     its answers: form and quotations

contracts/drivers.json is written by hand: the documentation of each driver, and
what to test: clock rates, largest size and shortest duration of a request.
contracts/<driver>.json is the answer of the language model. A driver has the name
of its adapter in firmware/target/adapters.
"""

from __future__ import annotations

import argparse
import bisect
import json
import os
import re
import sys

from host.method import Contract, Start, Stop

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FOLDER = os.path.join(REPO, "contracts")


def read(path: str) -> str:
    with open(path, encoding="utf-8", errors="replace") as file:
        return file.read()


DRIVERS = json.loads(read(os.path.join(FOLDER, "drivers.json")))


def adapter(driver: str) -> str:
    """The C source of an adapter."""
    return read(os.path.join(REPO, "firmware", "target", "adapters", driver, "adapter.c"))


def sources(driver: str) -> list[str]:
    """Paths of the documentation of a driver."""
    return [os.path.join(os.environ["WS"], path) for path in DRIVERS[driver]["documentation"]]


# ---- the answer of the language model ---------------------------------------

def answer_of(driver: str) -> dict:
    """The JSON object in contracts/<driver>.json. Text around it is ignored."""
    text = read(os.path.join(FOLDER, driver + ".json"))
    return json.loads(text[text.index("{"):text.rindex("}") + 1])


def contract_of(answer: dict, test: dict) -> Contract:
    """The contract for an answer and an entry of drivers.json."""
    calls = tuple(Start(call["ok"], call["full"], test["most"]) if call["type"] == "start" else
                  Stop(call["ok"], call["idle"], call["reports"]) for call in answer["calls"])
    return Contract(calls, answer["whole"] or "", answer["cut"] or "", answer["capacity"],
                    tuple(test["clocks"]), tuple(test["speeds"]))


CONTRACTS = {driver: contract_of(answer_of(driver), DRIVERS[driver]) for driver in DRIVERS
             if os.path.exists(os.path.join(FOLDER, driver + ".json"))}


# ---- the documentation without the code -------------------------------------

TOKEN = re.compile(r"""/\*.*?\*/ | //[^\n]*                     # comment
                     | ^[ \t]*\#(?:/\*.*?\*/|\\\n|[^\n])*      # preprocessor line
                     | "(?:\\.|[^"\\])*" | '(?:\\.|[^'\\])*'
                     | [{};] | [^/"'{};\n]+ | .""", re.S | re.M | re.X)


def documentation(path: str) -> str:
    """A C file without function bodies, and a .c file also without static functions.

    The comments and declarations that are left are what the caller can read. A
    mistake in the code cannot get into the contract.
    """
    kept, part, code, blocks = [], [], "", []
    for token in TOKEN.findall(read(path)):
        comment, directive = token.startswith(("/*", "//")), token.lstrip().startswith("#")
        if "body" not in blocks:
            part.append(token)
        if token == "{":
            before = code.rstrip()
            blocks.append("body" if before.endswith(")") and "data" not in blocks else
                          "extern" if before.endswith('"') else "data")
            if blocks[-1] == "body":
                part[-1] = ";"
        elif token == "}":
            blocks.pop()
        if not comment and not directive:
            code += token
        if not set(blocks) - {"extern"} and (token in ("{", "}", ";") or directive and not code.strip()):
            if not (path.endswith(".c") and re.match(r"\s*(__weak\s+)?static\b", code)):
                kept += part
            part, code = [], ""
    return re.sub(r"\n{3,}", "\n\n", "".join(kept + part))


def prompt(driver: str) -> str:
    """The whole input for the language model."""
    parts = [("Adapter: adapter.c", adapter(driver))]
    parts += [(f"Documentation: {os.path.basename(path)}", documentation(path)) for path in sources(driver)]
    return read(os.path.join(FOLDER, "prompt.md")) + "".join(
        f"\n# {title}\n\n```c\n{text.strip()}\n```\n" for title, text in parts)


# ---- check of an answer -----------------------------------------------------

def lines_of(passage: str, text: str) -> list[int]:
    """Lines at which the passage stands in the text. White space and comment stars do not count."""
    starts, length, words = [], 0, []
    for word in re.finditer(r"[^\s*]+", text):
        starts.append(length)
        words.append(word)
        length += len(word[0]) + 1
    plain, passage = " ".join(word[0] for word in words), " ".join(re.findall(r"[^\s*]+", passage))
    return [text.count("\n", 0, words[bisect.bisect_right(starts, match.start()) - 1].start()) + 1
            for match in re.finditer(re.escape(passage), plain)]


def places(driver: str, quotation: str, name: str = "") -> list[str | None]:
    """`file:line` of each passage of a quotation, None if it is not in the documentation.

    A passage that stands there more than once is taken from the comment above the
    function `name`, or else from the first place.
    """
    result = []
    for passage in quotation.split(" ... "):
        found = None
        for path in sources(driver):
            if found is None and lines_of(passage, documentation(path)):
                text = read(path)
                lines = lines_of(passage, text)
                function = re.search(rf"^\w[^\n;]*\b{name}\(", text, re.M) if name else None
                end = text.count("\n", 0, function.start()) + 1 if function else 0
                found = f"{os.path.basename(path)}:{max([n for n in lines if n <= end], default=lines[0])}"
        result.append(found)
    return result


FIELDS = {"start": ("ok", "full"), "stop": ("ok", "idle", "reports")}


def faults(driver: str, answer: dict) -> list[str]:
    """What is wrong with the form or with the quotations of an answer."""
    bad, code = [], adapter(driver)
    count = len(re.search(r"adapter_calls\[\] = \{(.*?)\}", code, re.S)[1].split(","))
    if len(answer["calls"]) != count:
        bad.append(f"{len(answer['calls'])} calls, the adapter has {count}")
    letters = (answer["whole"] or "") + (answer["cut"] or "")
    for letter in sorted(set(letters)):
        if f"'{letter}'" not in code or letters.count(letter) > 1:
            bad.append(f"letter {letter}: not in the adapter, or given twice")
    parts = [(call["name"], call, FIELDS[call["type"]]) for call in answer["calls"]]
    for name, part, fields in [*parts, ("contract", answer, ("whole", "cut", "capacity"))]:
        for field in fields:
            value, quotation = part[field], part["quotes"].get(field)
            if field == "ok" and value is None:
                bad.append(f"{name}: ok is needed")
            if field == "reports" and value not in (None, "request", "stop", "return"):
                bad.append(f"{name}: reports is {value!r}")
            if (value in (None, "")) != (quotation is None):
                bad.append(f"{name}: {field} is {value!r}, its quotation is {quotation!r}")
            elif quotation is not None and None in places(driver, quotation):
                bad.append(f"{name}: {field}: not in the documentation: {quotation}")
    return bad


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("action", choices=["prompt", "check"])
    parser.add_argument("driver", nargs="*", help="name of an adapter, by default all")
    args = parser.parse_args()
    failed = False
    for driver in args.driver or DRIVERS:
        if args.action == "prompt":
            print(prompt(driver), end="")
            continue
        try:
            bad = faults(driver, answer_of(driver))
        except (OSError, ValueError, KeyError) as error:
            bad = [f"{type(error).__name__}: {error}"]
        failed |= bool(bad)
        print(f"{driver}: {'; '.join(bad) or 'ok'}")
    sys.exit(failed)


if __name__ == "__main__":
    main()
