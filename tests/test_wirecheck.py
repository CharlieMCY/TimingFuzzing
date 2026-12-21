"""Tests of host.wirecheck: a model of the wires, and a pseudo-terminal
playing the Zephyr shell."""

import pytest

from host.protocol import BoardError
from host.serialport import Port
from host.wirecheck import ShellError, TargetShell, check, diagnose, report

from fakes import fake_board

PROMPT = b"\x1b[1;32muart:~$ \x1b[m"


PINS = [10, 12, 15, 9]


class Bench:
    """Target pins wired to the observer inputs.

    `wires` maps observer channel to target pin (None: no wire). `short`: two
    channels whose wires touch; the low level wins.
    """

    OPEN = {1: 1, 2: 0, 3: 0, 4: 1}  # what an observer input happens to show when nothing drives it

    def __init__(self, wires=None, short=()):
        self.wires = {1: 10, 2: 12, 3: 15, 4: 9} if wires is None else wires
        self.short = short
        self.output = {}  # target output pins and their levels

    def conf(self, pin, flags):
        if flags.startswith("o"):
            self.output[pin] = int(flags[1:] or 0)
        else:
            self.output.pop(pin, None)

    def set(self, pin, level):
        self.output[pin] = level

    def channels(self):
        levels = {ch: self.output.get(pin, self.OPEN[ch]) if pin is not None else self.OPEN[ch]
                  for ch, pin in self.wires.items()}
        if self.short:
            low = min(levels[ch] for ch in self.short)
            levels.update(dict.fromkeys(self.short, low))
        return tuple(levels[ch] for ch in sorted(levels))

    def get(self, pin):
        for ch, wired in self.wires.items():
            if wired == pin:
                return self.channels()[ch - 1]
        return self.output.get(pin, 0)


def run(bench, pins=PINS):
    rows = check(bench, bench.channels, pins)
    return rows, diagnose(rows, pins)


def test_correct_wiring_passes():
    rows, hints = run(Bench())
    assert [row.observer for row in rows] == [(0, 0, 0, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1),
                                              (1, 1, 1, 1)]
    assert all(row.ok for row in rows) and hints == []
    assert "wiring" not in report(rows, PINS) and report(rows, PINS).count("OK") == 6
    two, hints = run(Bench(wires={1: 10, 2: 12}), [10, 12])                  # only the first two wires
    assert [row.observer for row in two] == [(0, 0), (1, 0), (0, 1), (1, 1)] and hints == []


def test_swapped_wires_are_reported():
    rows, hints = run(Bench(wires={1: 10, 2: 12, 3: 9, 4: 15}))
    assert not all(row.ok for row in rows)
    assert hints == ["Channel 3 (PC8) follows target pin 9, not 15: check which holes the wires are in.",
                     "Channel 4 (PC9) follows target pin 15, not 9: check which holes the wires are in."]


def test_touching_wires_are_reported():
    _, hints = run(Bench(short=(3, 4)))
    assert hints == ["Channel 3 (PC8) is high only when all pins are high: its wire touches another one.",
                     "Channel 4 (PC9) is high only when all pins are high: its wire touches another one."]


def test_missing_wire_is_reported():
    _, hints = run(Bench(wires={1: None, 2: 12, 3: 15, 4: 9}))
    assert len(hints) == 1 and hints[0].startswith("Channel 1 (PC6) stays at 1:")
    _, hints = run(Bench(wires={1: 10, 2: 12, 3: None, 4: 9}))
    assert len(hints) == 1 and hints[0].startswith("Channel 3 (PC8) stays at 0:")


def test_target_pins_are_inputs_again_after_an_error():
    bench = Bench()
    calls = []

    def failing_observer():
        calls.append(1)
        if len(calls) == 2:
            raise BoardError("ERR 0 UNKNOWN")
        return bench.channels()

    with pytest.raises(BoardError):
        check(bench, failing_observer, PINS)
    assert bench.output == {}


def zephyr_shell(levels):
    """Echo each command, print its output and the prompt, as the GPIO shell does."""
    def answer(command):
        words = command.split()
        out = command.encode() + b"\r\n"
        if words[:2] == ["gpio", "get"]:
            out += b"%d\r\n" % levels[int(words[3])]
        elif words[:2] == ["gpio", "conf"] and words[4] not in ("o0", "i"):
            out += b"\x1b[1;31mUnknown: 'x'\r\n\x1b[mconf - Configure GPIO pin\r\n"
        return out + PROMPT
    return answer


def test_shell_get_skips_the_echo_and_reads_the_value(board):
    board_fd, path = board
    with fake_board(board_fd, zephyr_shell({10: 1, 12: 0}), eol=b"\r") as seen, \
            Port(path, quiet=0.05) as port:
        shell = TargetShell(port, "gpio@48000400")
        shell.conf(10, "o0")
        assert (shell.get(10), shell.get(12)) == (1, 0)
    assert seen.requests == ["gpio conf gpio@48000400 10 o0", "gpio get gpio@48000400 10",
                             "gpio get gpio@48000400 12"]


def test_shell_error_is_raised_by_the_next_get(board):
    board_fd, path = board
    with fake_board(board_fd, zephyr_shell({10: 0}), eol=b"\r"), Port(path, quiet=0.05) as port:
        shell = TargetShell(port, "gpio@48000400")
        shell.conf(10, "x")
        with pytest.raises(ShellError, match="target shell: Unknown: 'x'"):
            shell.get(10)


def test_shell_without_reply_raises(board):
    _, path = board
    with Port(path, quiet=0.05) as port:
        with pytest.raises(ShellError, match="no reply"):
            TargetShell(port, "gpio@48000400", timeout=0.2).get(10)
