"""Contracts of the drivers under test.

    python -m host.contracts prompt <driver>         the input for a language model that writes the contract
    python -m host.contracts check [<driver>...]     the contracts: form and quotations

contracts/drivers.json names the calls and the documentation of each driver.
contracts/<driver>.json is the answer of the language model.
"""

from __future__ import annotations

import argparse
import bisect
import json
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FOLDER = os.path.join(REPO, "contracts")


def read(path: str) -> str:
    with open(path, encoding="utf-8", errors="replace") as file:
        return file.read()


DRIVERS = json.loads(read(os.path.join(FOLDER, "drivers.json")))
"""Where the documentation of each driver is."""
def sources(driver: str) -> list[str]:
    """Paths of the documentation of a driver."""
    return [os.path.join(os.environ["WS"], path) for path in DRIVERS[driver]["documentation"]]


# ---- the answer of the language model ---------------------------------------

MEANINGS = ("whole", "cut", "taken", "flushed")
"""The fields of a contract that hold notifications, each by its meaning."""


def answer_of(driver: str) -> dict:
    """The JSON object in contracts/<driver>.json. Text around it is ignored."""
    text = read(os.path.join(FOLDER, driver + ".json"))
    return json.loads(text[text.index("{"):text.rindex("}") + 1])


# ---- the documentation without the code -------------------------------------

TOKEN = re.compile(r"""/\*.*?\*/ | //[^\n]*                     # comment
                     | ^[ \t]*\#(?:/\*.*?\*/|\\\n|[^\n])*      # preprocessor line
                     | "(?:\\.|[^"\\])*" | '(?:\\.|[^'\\])*'
                     | [{};] | [^/"'{};\n]+ | .""", re.S | re.M | re.X)


def documentation(path: str) -> str:
    """A C file without function bodies, and a .c file also without static functions.

    The comments and declarations that are left are what the caller can read.
    Preprocessor lines stay whole, macros with them, and so do the bodies inside
    a class or a namespace: some code of the headers is left. A file that is no C
    file, such as a manual page, is documentation as a whole.
    """
    if not path.endswith((".c", ".h", ".inc")):
        return re.sub(r"\n{3,}", "\n\n", read(path))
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
    """The whole input for the language model that writes the contract: the task
    with the structure of a contract, the calls of the driver, and its documentation."""
    calls = "".join(f"{n}. `{call}`\n" for n, call in enumerate(DRIVERS[driver]["calls"], 1))
    parts = [(f"Documentation: {os.path.basename(path)}", documentation(path)) for path in sources(driver)]
    return (read(os.path.join(FOLDER, "prompt.md")) + "\n# Calls of this driver\n\n" + calls +
            "".join(block(title, text) for title, text in parts))


def block(title: str, text: str) -> str:
    """One part of the prompt under its heading, as a code block. A manual page
    in Markdown has code blocks of its own and gets a longer fence."""
    fence, language = ("````", "markdown") if title.endswith(".md") else ("```", "c")
    return f"\n# {title}\n\n{fence}{language}\n{text.strip()}\n{fence}\n"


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
    function of the call `name`, or else from the first place.
    """
    result, name = [], re.split(r"::|\.", re.match(r"[\w:.]*", name)[0])[-1]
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


RETURNS = {"start": ("ok", "full"), "stop": ("ok", "idle"), "query": ("busy", "idle")}
"""The fields of `return` in a call of each type."""

NAME = re.compile(r"([A-Za-z_][\w:.]*)(?: (?:==|!=|<|>|&) -?(?:0[xX][0-9A-Fa-f]+|\d+))?")
"""A notification in a contract: its identifier or its word in the documentation,
and, if one callback tells different things, the condition on the number that it
passes."""


def faults(driver: str, answer: dict) -> list[str]:
    """What is wrong with the form or with the quotations of an answer (docs/contract.md)."""
    bad, wanted = [], DRIVERS[driver]["calls"]
    if [call["call"] for call in answer["calls"]] != wanted:
        bad.append(f"calls {[call['call'] for call in answer['calls']]}, the driver has {wanted}")
    text = "\n".join(documentation(path) for path in sources(driver))
    notifications, told = answer["notifications"], []
    if sorted(notifications) != sorted(MEANINGS):
        bad.append(f"notifications has {sorted(notifications)}")
    for meaning in MEANINGS:
        names = notifications.get(meaning)
        if names is not None and not (isinstance(names, list) and names and all(isinstance(name, str) for name in names)):
            bad.append(f"{meaning} is {names!r}, no list of names")
        else:
            told += names or []
    for name in sorted(set(told)):
        match = NAME.fullmatch(name)
        if not match:
            bad.append(f"notification {name}: no name of the form that the prompt gives")
        elif not re.search(rf"(?<![\w]){re.escape(match[1])}(?![\w])", text):
            bad.append(f"notification {name}: {match[1]} is not in the documentation")
        elif told.count(name) > 1:
            bad.append(f"notification {name}: given twice")
    parts = []
    for call in answer["calls"]:
        fields = RETURNS[call["type"]]
        if sorted(call["return"]) != sorted(fields):
            bad.append(f"{call['call']}: return has {sorted(call['return'])}")
        values = {field: call["return"].get(field) for field in fields}
        if call["type"] == "stop":
            values["reports"] = call.get("reports")
        parts.append((call["call"], values, call["quotes"]))
    parts.append(("contract", {**{meaning: notifications.get(meaning) for meaning in MEANINGS},
                               "capacity": answer.get("capacity")}, answer["quotes"]))
    for name, values, quotes in parts:
        for field, value in values.items():
            quotation = quotes.get(field) or None                # an empty quotation is none
            if field == "ok" and value is None:
                bad.append(f"{name}: ok is needed")
            if field == "reports" and value not in (None, "request", "stop", "return"):
                bad.append(f"{name}: reports is {value!r}")
            if (value is None) != (quotation is None):
                bad.append(f"{name}: {field} is {value!r}, its quotation is {quotation!r}")
            elif quotation is not None and None in places(driver, quotation):
                bad.append(f"{name}: {field}: not in the documentation: {quotation}")
    return bad


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("action", choices=["prompt", "check"])
    parser.add_argument("driver", nargs="*", help="name of a driver, by default all")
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
