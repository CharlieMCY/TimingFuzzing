"""Checks of the Zephyr GPIO shell on the connected target.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the GPIO shell
(TGT_SHELL_ELF, default build/shell/zephyr/zephyr.elf) and leave it running.
"""

import os

import pytest

from host import openocd
from host.openocd import Probe
from host.serialport import Port, PortTimeout

pytestmark = pytest.mark.skipif(os.environ.get("BENCH_HW") != "1",
                                reason="set BENCH_HW=1 to use the connected target")

SHELL_ELF = os.environ.get("TGT_SHELL_ELF",
                           os.path.join(os.environ.get("OUT", "build"), "shell/zephyr/zephyr.elf"))
DEVICES = r"gpio@48000400\s+gpiob"
LEFTOVER = "y\x1b[Dy\x1b[D"
"""Input found in the shell after a power cycle: "yy" with the cursor at the line start."""


@pytest.fixture(scope="module")
def shell():
    result = openocd.flash(Probe.from_env("TGT"), SHELL_ELF)
    assert result.ok, result.output
    with Port(os.environ["TGT"], quiet=0.5) as port:
        yield port


def test_partial_line_spoils_the_next_command(shell):
    shell.cancel_line()
    shell.write_line(LEFTOVER, eol=b"")
    shell.drain()
    with pytest.raises(PortTimeout) as info:
        shell.request("gpio devices", DEVICES, timeout=2.0, eol=b"\r")
    assert not any("gpiob" in line for line in info.value.skipped)


def test_cancel_line_drops_the_partial_line(shell):
    shell.write_line(LEFTOVER, eol=b"")
    shell.drain()
    shell.cancel_line()
    shell.request("gpio devices", DEVICES, timeout=3.0, eol=b"\r")
