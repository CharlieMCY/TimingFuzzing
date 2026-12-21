"""The bench boards in the hardware tests: which tests can run, firmware images,
flashing, and single exchanges on an open port.

Environment, with defaults: OBS_IMAGE (build/$CHIP/observer.bin), TGT_BUILD
(zephyr-uart-tx-fixed) and TGT_IMAGE (the image of that build).
"""

import os
import subprocess

import pytest

from host import openocd
from host.campaign import image_of
from host.openocd import Probe
from host.protocol import seal

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.environ.get("OUT", os.path.join(REPO, "build"))
CHIP = os.environ.get("CHIP", "f767")
OBSERVER_IMAGE = os.environ.get("OBS_IMAGE", os.path.join(OUT, CHIP, "observer.bin"))
TARGET_BUILD = os.environ.get("TGT_BUILD", "zephyr-uart-tx-fixed")
TARGET_IMAGE = os.environ.get("TGT_IMAGE", image_of(TARGET_BUILD))
OBSERVER_PING = seal(f"O 2 {CHIP} 16000000 4")
TARGET_PING = seal(f"T 2 {TARGET_BUILD} 80000000")


def needs(board):
    """Skip a test without BENCH_HW=1, or without the port of the board: TGT or OBS."""
    return pytest.mark.skipif(os.environ.get("BENCH_HW") != "1" or board not in os.environ,
                              reason=f"set BENCH_HW=1 to use the connected board {board}")


def flash_observer(attempts=3):
    """Write the observer image through the ROM bootloader and start it.

    A transfer that loses USB packets stops the write with an error; the write
    then starts again, up to `attempts` times.
    """
    outputs = []
    for _ in range(attempts):
        done = subprocess.run(["bash", "-c",
                               'source ./env.sh >/dev/null && obs_stm32flash -w "$1" -v',
                               "bash", OBSERVER_IMAGE], cwd=REPO, capture_output=True, text=True,
                              timeout=300)
        if done.returncode == 0:
            return
        outputs.append(done.stdout + done.stderr)
    raise AssertionError("\n".join(outputs))


def flash_target():
    """Program the target image with OpenOCD and reset the target."""
    result = openocd.flash(Probe.from_env("TGT"), TARGET_IMAGE)
    assert result.ok, result.output


def reply(port, text, eol=b"\n"):
    """Send one request and return its reply line; no other line may follow."""
    port.write_line(text, eol)
    line = port.read_line(2.0)
    assert port.drain() == b""
    return line
