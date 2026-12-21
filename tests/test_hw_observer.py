"""Checks of the observer firmware on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the observer image
(tests/hwboards.py) through the ROM bootloader and leave it running. The line
handling is in test_hw_lines.py, the levels that PINS reports in
test_hw_target_firmware.py.
"""

import os
import re

import pytest

from host.protocol import Board, unseal
from host.serialport import Port

from hwboards import OBSERVER_PING, flash_observer, needs, reply

pytestmark = needs("OBS")


@pytest.fixture(scope="module")
def flashed():
    flash_observer()


@pytest.fixture
def observer(flashed):
    with Port(os.environ["OBS"], quiet=0.3) as port:
        assert port.cancel_line() == b""
        yield port


def test_ping_and_pins(observer):
    assert reply(observer, "PING") == OBSERVER_PING
    assert re.fullmatch(r"P [01] [01] [01] [01]", unseal(reply(observer, "PINS")))


def test_board_request_checks_the_reply(observer):
    pins = Board(observer).request("PINS", r"P ([01]) ([01]) ([01]) ([01])", retries=2)
    assert set(pins.groups()) <= {"0", "1"}
