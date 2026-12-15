"""Check the signal wires between the target and the observer (README Section 5.4).

The target runs the Zephyr GPIO shell (README Section 4.4); the observer runs
the bench firmware (README Section 5.3). The check drives the two target pins
through five level combinations, reads each combination back on the target
and with the observer's PINS, then makes the target pins inputs again.

Usage: python -m host.wirecheck [--device gpio@48000400] [--pins 10 12]
"""

from __future__ import annotations

import argparse
import dataclasses
import os
import re
import sys
from typing import Callable, Protocol

from host.protocol import Board, BoardError
from host.serialport import Port, PortError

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


def observer_pins(observer: Board) -> tuple[int, int]:
    """Levels of observer channels 1 and 2."""
    match = observer.request("PINS", r"P ([01]) ([01])", retries=2)
    return int(match[1]), int(match[2])


@dataclasses.dataclass
class Row:
    step: int
    action: str
    target: tuple[int, int]
    """Levels read back on the two target pins."""
    observer: tuple[int, int]
    expected: tuple[int, int]

    @property
    def ok(self) -> bool:
        return self.target == self.expected and self.observer == self.expected


def check(target: Pins, read_observer: Callable[[], tuple[int, int]],
          ch1: int, ch2: int) -> list[Row]:
    """Run the steps; target pin ch1 is wired to channel 1, ch2 to channel 2."""
    rows: list[Row] = []

    def record(action: str, expected: tuple[int, int]) -> None:
        levels = (target.get(ch1), target.get(ch2))
        rows.append(Row(len(rows) + 1, action, levels, read_observer(), expected))

    try:
        target.conf(ch1, "o0")
        target.conf(ch2, "o0")
        record(f"{ch1} and {ch2} output low", (0, 0))
        for pin, level, expected in ((ch1, 1, (1, 0)), (ch2, 1, (1, 1)),
                                     (ch1, 0, (0, 1)), (ch2, 0, (0, 0))):
            target.set(pin, level)
            record(f"{pin} {'high' if level else 'low'}", expected)
    finally:
        target.conf(ch1, "i")
        target.conf(ch2, "i")
    # Inputs without pulls: the observer's pull-up and pull-down set the levels.
    record(f"{ch1} and {ch2} input", (1, 0))
    return rows


def diagnose(rows: list[Row]) -> list[str]:
    """Hints for a failed check."""
    if all(row.ok for row in rows):
        return []
    hints = []
    driven = rows[:5]
    seen = [[row.observer[k] for row in driven] for k in (0, 1)]
    wanted = [[row.expected[k] for row in driven] for k in (0, 1)]
    if seen[0] == wanted[1] and seen[1] == wanted[0]:
        hints.append("Each observer input follows the other target pin: swap the two signal wires.")
    elif seen[0] == seen[1]:
        hints.append("Both observer inputs change together: check for a short between the two "
                     "signal wires.")
    else:
        for k, name in ((0, "PC6"), (1, "PC7")):
            if len(set(seen[k])) == 1:
                hints.append(f"Channel {k + 1} ({name}) stays at {seen[k][0]}: check its wire, "
                             "the pin positions, the ground wire, and any expansion module on "
                             "the pin.")
    if not hints and any(row.target != row.expected for row in rows):
        hints.append("The target pins do not follow the shell commands: check that the target "
                     "runs the GPIO shell and that the device and pin numbers are right.")
    if not hints:
        hints.append("Compare the wires with README Section 1.3.")
    return hints


def report(rows: list[Row], ch1: int, ch2: int) -> str:
    lines = [f"{'step':<5} {'target':<22} {'target ' + str(ch1) + ' ' + str(ch2):<14} "
             f"{'observer PINS':<14} {'expected':<9} result"]
    for row in rows:
        lines.append(f"{row.step:<5} {row.action:<22} {'%d %d' % row.target:<14} "
                     f"{'P %d %d' % row.observer:<14} {'%d %d' % row.expected:<9} "
                     f"{'OK' if row.ok else 'FAIL'}")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--device", default="gpio@48000400",
                        help="target GPIO controller (default: gpio@48000400, Pandora GPIOB)")
    parser.add_argument("--pins", nargs=2, type=int, default=(10, 12), metavar=("CH1", "CH2"),
                        help="target pins wired to observer channels 1 and 2 (default: 10 12)")
    args = parser.parse_args(argv)
    ch1, ch2 = args.pins
    try:
        with Port(os.environ["TGT"], quiet=0.3) as tgt, Port(os.environ["OBS"], quiet=0.3) as obs:
            tgt.cancel_line()
            obs.cancel_line()
            observer = Board(obs)
            print("observer:", observer.request("PING", r"O 1 \S+ \d+", retries=2)[0])
            rows = check(TargetShell(tgt, args.device), lambda: observer_pins(observer), ch1, ch2)
    except (ShellError, PortError, BoardError) as exc:
        print(f"wiring check stopped: {exc}", file=sys.stderr)
        return 2
    print(report(rows, ch1, ch2))
    for hint in diagnose(rows):
        print(hint)
    ok = all(row.ok for row in rows)
    print("wiring OK" if ok else "wiring FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
