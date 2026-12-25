"""Check the signal wires between the target and the observer (README Section 5).

The target runs the Zephyr GPIO shell, the observer runs its firmware. The
check drives all wired target pins low, then each of them high alone, then all
high, reads every combination back on the target and with the observer's PINS,
and makes the target pins inputs again.

Usage: python -m host.wirecheck [--device gpio@48000400] [--pins 10 12 15 9]
"""

from __future__ import annotations

import argparse
import dataclasses
import os
import re
import sys
from typing import Callable, Protocol

from host.protocol import Board, BoardError
from host.serialport import SHELL_BAUD, Port, PortError

ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")
"""Terminal control sequences in the shell output."""


class ShellError(Exception):
    """The target shell printed an error or did not answer."""


class Pins(Protocol):
    """GPIO access on the target."""

    def conf(self, pin: int, flags: str) -> None: ...
    def set(self, pin: int, level: int) -> None: ...
    def get(self, pin: int) -> int: ...


class TargetShell:
    """GPIO commands through the Zephyr shell on the target serial port."""

    def __init__(self, port: Port, device: str, timeout: float = 2.0):
        self.port = port
        self.device = device
        self.timeout = timeout
        self.sent: list[str] = []

    def _send(self, command: str) -> None:
        self.port.write_line(command, eol=b"\r")
        self.sent.append(command)

    def conf(self, pin: int, flags: str) -> None:
        self._send(f"gpio conf {self.device} {pin} {flags}")

    def set(self, pin: int, level: int) -> None:
        self._send(f"gpio set {self.device} {pin} {level}")

    def get(self, pin: int) -> int:
        """Read the pin level. The shell runs commands in order, so the value
        also shows that the commands sent before it have run."""
        self._send(f"gpio get {self.device} {pin}")
        while True:
            try:
                line = ANSI.sub("", self.port.read_line(self.timeout)).strip()
            except PortError as exc:
                raise ShellError(f"no reply from the target shell to {self.sent[-1]!r}") from exc
            if line in ("0", "1"):
                return int(line)
            if line and not any(command in line for command in self.sent):  # not an echo
                raise ShellError(f"target shell: {line}")


INPUTS = ("PC6", "PC7", "PC8", "PC9")
"""Observer pin of each channel."""


def observer_pins(observer: Board) -> tuple[int, ...]:
    """Levels of the observer channels."""
    match = observer.request("PINS", r"P ([01]) ([01]) ([01]) ([01])", retries=2)
    return tuple(int(match[n]) for n in range(1, 5))


@dataclasses.dataclass
class Row:
    step: int
    action: str
    target: tuple[int, ...]
    """Levels read back on the target pins."""
    observer: tuple[int, ...]
    expected: tuple[int, ...]

    @property
    def ok(self) -> bool:
        return self.target == self.expected and self.observer == self.expected


def check(target: Pins, read_observer: Callable[[], tuple[int, ...]], pins: list[int]) -> list[Row]:
    """Run the steps; target pin pins[k] is wired to channel k + 1. All pins are
    driven low, then each in turn is high alone, then all are high. In the end
    all are inputs again."""
    rows: list[Row] = []

    def record(action: str, expected: tuple[int, ...]) -> None:
        levels = tuple(target.get(pin) for pin in pins)     # also shows that the commands before have run
        rows.append(Row(len(rows) + 1, action, levels, tuple(read_observer())[:len(pins)], expected))

    try:
        for pin in pins:
            target.conf(pin, "o0")
        record("all output low", (0,) * len(pins))
        for k, pin in enumerate(pins):
            target.set(pin, 1)
            record(f"{pin} high", tuple(int(n == k) for n in range(len(pins))))
            target.set(pin, 0)
        for pin in pins:
            target.set(pin, 1)
        record("all output high", (1,) * len(pins))
    finally:
        for pin in pins:
            target.conf(pin, "i")
    return rows


def diagnose(rows: list[Row], pins: list[int]) -> list[str]:
    """Hints for a failed check."""
    if all(row.ok for row in rows):
        return []
    hints = []
    alone, together = rows[1:1 + len(pins)], rows[1 + len(pins)]   # in row k of `alone` only pins[k] is high
    for k, name in enumerate(INPUTS[:len(pins)]):
        high = [pins[n] for n, row in enumerate(alone) if row.observer[k]]
        if high == [pins[k]] and together.observer[k]:
            continue
        if not high and together.observer[k]:
            hints.append(f"Channel {k + 1} ({name}) is high only when all pins are high: its wire "
                         "touches another one.")
        elif not high or len(high) == len(pins):
            hints.append(f"Channel {k + 1} ({name}) stays at {int(bool(high))}: check its wire, the pin "
                         "positions, the ground wire, and any module or card on the pin.")
        elif len(high) == 1:
            hints.append(f"Channel {k + 1} ({name}) follows target pin {high[0]}, not {pins[k]}: "
                         "check which holes the wires are in.")
        else:
            hints.append(f"Channel {k + 1} ({name}) follows target pins {' and '.join(map(str, high))}: "
                         "check for wires that touch.")
    if not hints and any(row.target != row.expected for row in rows):
        hints.append("The target pins do not follow the shell commands: check that the target "
                     "runs the GPIO shell and that the device and pin numbers are right.")
    if not hints:
        hints.append("Compare the wires with README Section 1.2.")
    return hints


def report(rows: list[Row], pins: list[int]) -> str:
    def text(levels: tuple[int, ...]) -> str:
        return " ".join(map(str, levels))

    width = max(2 * len(pins) + 1, 12)
    lines = [f"{'step':<5} {'target':<16} {'target ' + text(tuple(pins)):<{width + 8}} "
             f"{'observer PINS':<{width + 3}} {'expected':<{width}} result"]
    for row in rows:
        lines.append(f"{row.step:<5} {row.action:<16} {text(row.target):<{width + 8}} "
                     f"{'P ' + text(row.observer):<{width + 3}} {text(row.expected):<{width}} "
                     f"{'OK' if row.ok else 'FAIL'}")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--device", default="gpio@48000400",
                        help="target GPIO controller (default: gpio@48000400, Pandora GPIOB)")
    parser.add_argument("--pins", nargs="+", type=int, default=[10, 12, 15, 9], metavar="PIN",
                        help="target pins wired to observer channels 1, 2, ... (default: 10 12 15 9)")
    args = parser.parse_args(argv)
    pins = args.pins
    try:
        with Port(os.environ["TGT"], SHELL_BAUD, quiet=0.3) as tgt, Port(os.environ["OBS"], quiet=0.3) as obs:
            tgt.cancel_line()
            obs.cancel_line()
            observer = Board(obs)
            print("observer:", observer.request("PING", r"O 2 \S+ \d+ \d+", retries=2)[0])
            rows = check(TargetShell(tgt, args.device), lambda: observer_pins(observer), pins)
    except (ShellError, PortError, BoardError) as exc:
        print(f"wiring check stopped: {exc}", file=sys.stderr)
        return 2
    print(report(rows, pins))
    for hint in diagnose(rows, pins):
        print(hint)
    ok = all(row.ok for row in rows)
    print("wiring OK" if ok else "wiring FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
