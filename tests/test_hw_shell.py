"""Checks of reset, flashing and serial input with the Zephyr GPIO shell on the target.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the GPIO shell
(docs/observer.md), build/shell/zephyr/zephyr.elf, and leave it running. It
prints its prompt once at every start and then idles in WFI.
"""

import dataclasses
import os
import signal

import pytest

from host import openocd
from host.openocd import Probe
from host.serialport import Port, PortTimeout

from hwboards import OUT, needs

pytestmark = needs("TGT")

SHELL_ELF = os.path.join(OUT, "shell/zephyr/zephyr.elf")
DEVICES = r"gpio@48000400\s+gpiob"
LEFTOVER = "y\x1b[Dy\x1b[D"
"""Input found in the shell after a power cycle: "yy" with the cursor at the line start."""


@pytest.fixture(scope="module")
def probe():
    probe = Probe.from_env("TGT")
    result = openocd.flash(probe, SHELL_ELF)
    assert result.ok, result.output
    return probe


@pytest.fixture
def shell(probe):
    with Port(os.environ["TGT"], quiet=0.5) as port:
        yield port


def test_each_reset_gives_exactly_one_boot(probe):
    for _ in range(3):
        result = openocd.reset(probe)  # the port is closed: the probe may hold this boot
        assert result.ok, result.output
        with Port(os.environ["TGT"], quiet=1.0) as port:
            result = openocd.reset(probe)
            assert result.ok, result.output
            assert port.drain().count(b"uart:~$") == 1


def test_server_that_never_exits_is_stopped_on_timeout(probe):
    result = openocd.run(probe.base_args() + ["-c", "init"], timeout=3.0)
    assert result.timed_out
    assert result.returncode == -signal.SIGTERM
    assert "shutdown command invoked" in result.output


def test_flash_connects_from_the_power_on_state(probe):
    # Clear DBGMCU_CR while the firmware idles, as after power-on.
    clear = probe.base_args() + ["-c", "init", "-c", "reset run", "-c", "sleep 300",
                                 "-c", "mww 0xE0042004 0", "-c", "shutdown"]
    assert openocd.run(clear, timeout=15.0).ok
    without_reset = dataclasses.replace(probe, srst=False).base_args()
    result = openocd.run(without_reset + ["-c", "init", "-c", "mdw 0xE0042000", "-c", "shutdown"],
                         timeout=15.0)
    assert not result.ok
    result = openocd.flash(probe, SHELL_ELF)
    assert result.ok, result.output
    assert "** Verified OK **" in result.output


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
