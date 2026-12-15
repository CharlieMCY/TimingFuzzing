"""Checks of the target serial port and probe on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The target must run a firmware
that prints a line matching TGT_BOOT_RE (default "Booting Zephyr OS") at every
start, for example Hello World. The tests reset the target; they do not flash it.
"""

import os
import signal

import pytest

from host import openocd
from host.openocd import Probe
from host.serialport import Port, PortTimeout

pytestmark = pytest.mark.skipif(os.environ.get("BENCH_HW") != "1",
                                reason="set BENCH_HW=1 to use the connected target")

BOOT_RE = os.environ.get("TGT_BOOT_RE", r"Booting Zephyr OS")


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
    args = probe.base_args() + ["-c", "reset_config none", "-c", "adapter speed 1000", "-c", "init"]
    result = openocd.run(args, timeout=3.0)
    assert result.timed_out
    assert result.returncode == -signal.SIGTERM
    assert "shutdown command invoked" in result.output
