"""Checks of the target serial port and probe on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash Hello World
(TGT_TEST_ELF, default build/hello/zephyr/zephyr.elf), which prints a line
matching TGT_BOOT_RE (default "Booting Zephyr OS") at every start and then
idles in WFI, reset the target, and leave Hello World running.
"""

import dataclasses
import os
import signal

import pytest

from host import openocd
from host.openocd import Probe
from host.serialport import Port, PortTimeout

pytestmark = pytest.mark.skipif(os.environ.get("BENCH_HW") != "1",
                                reason="set BENCH_HW=1 to use the connected target")

BOOT_RE = os.environ.get("TGT_BOOT_RE", r"Booting Zephyr OS")
TEST_ELF = os.environ.get("TGT_TEST_ELF",
                          os.path.join(os.environ.get("OUT", "build"), "hello/zephyr/zephyr.elf"))


@pytest.fixture(scope="module", autouse=True)
def hello_world():
    result = openocd.flash(Probe.from_env("TGT"), TEST_ELF)
    assert result.ok, result.output


@pytest.fixture
def probe():
    return Probe.from_env("TGT")


def test_each_reset_gives_exactly_one_boot(probe):
    for _ in range(3):
        result = openocd.reset(probe)  # the port is closed: the probe may hold this boot
        assert result.ok, result.output
        with Port(os.environ["TGT"]) as port:
            result = openocd.reset(probe)
            assert result.ok, result.output
            port.wait_for(BOOT_RE, timeout=5.0)
            with pytest.raises(PortTimeout):
                port.wait_for(BOOT_RE, timeout=1.0)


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
    result = openocd.flash(probe, TEST_ELF)
    assert result.ok, result.output
    assert "** Verified OK **" in result.output
