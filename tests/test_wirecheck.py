"""Tests of host.wirecheck: a model of the wires, and a pseudo-terminal
playing the Zephyr shell."""

import pytest

from host.protocol import BoardError
from host.serialport import Port
from host.wirecheck import ShellError, TargetShell, check, diagnose

from fakes import fake_board

PROMPT = b"\x1b[1;32muart:~$ \x1b[m"


class Bench:
    """Target pins wired to the observer inputs.

    `wires` maps observer channel to target pin (None: no wire). With `short`,
    the two signal wires touch and the low level wins.
    """

    PULL = {1: 1, 2: 0}  # observer PC6 pull-up, PC7 pull-down

    def __init__(self, wires=None, short=False):
        self.wires = {1: 10, 2: 12} if wires is None else wires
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
        levels = {ch: self.output.get(pin, self.PULL[ch]) if pin is not None else self.PULL[ch]
                  for ch, pin in self.wires.items()}
        if self.short:
            low = min(levels.values())
            levels = {1: low, 2: low}
        return levels[1], levels[2]

    def get(self, pin):
        for ch, wired in self.wires.items():
            if wired == pin:
                return self.channels()[ch - 1]
        return self.output.get(pin, 0)


def run(bench):
    rows = check(bench, bench.channels, 10, 12)
    return rows, diagnose(rows)


def test_correct_wiring_passes():
    rows, hints = run(Bench())
    assert [row.observer for row in rows] == [(0, 0), (1, 0), (1, 1), (0, 1), (0, 0), (1, 0)]
    assert all(row.ok for row in rows)
    assert hints == []


def test_swapped_wires_are_reported():
    rows, hints = run(Bench(wires={1: 12, 2: 10}))
    assert not all(row.ok for row in rows)
    assert hints == ["Each observer input follows the other target pin: swap the two signal wires."]


def test_touching_wires_are_reported():
    _, hints = run(Bench(short=True))
    assert hints == ["Both observer inputs change together: check for a short between the two "
                     "signal wires."]


def test_missing_wire_is_reported():
    _, hints = run(Bench(wires={1: None, 2: 12}))
    assert len(hints) == 1 and hints[0].startswith("Channel 1 (PC6) stays at 1:")


def test_target_pins_are_inputs_again_after_an_error():
    bench = Bench()
    calls = []

    def failing_observer():
        calls.append(1)
        if len(calls) == 2:
            raise BoardError("ERR 0 UNKNOWN")
        return bench.channels()

    with pytest.raises(BoardError):
        check(bench, failing_observer, 10, 12)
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
