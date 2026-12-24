"""Tests of the reader of the minimal programs (host/minimal.py)."""

import pytest

from host.minimal import lines
from host.serialport import PortTimeout


class Console:
    """A port that gives the lines of a program."""

    def __init__(self, text):
        self.left = list(text)

    def read_line(self, timeout):
        if not self.left:
            raise PortTimeout("no complete line")
        return self.left.pop(0)


def test_lines_end_with_done():
    assert lines(Console(["c7l", "", "a delay in CPU cycles", "0-700: abort complete callback", "done", "more"]), 1) == [
        "a delay in CPU cycles", "0-700: abort complete callback"]


def test_lines_begin_after_the_last_empty_line():
    assert lines(Console(["", "the start message of a framework", "", "", "a delay in CPU cycles", "done"]), 1) == [
        "a delay in CPU cycles"]


def test_a_program_that_does_not_finish_is_an_error():
    with pytest.raises(PortTimeout):
        lines(Console(["", "0-700: abort complete callback"]), 1)
