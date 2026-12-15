"""Checks of the observer firmware on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the observer image
(tests/hwboards.py) through the ROM bootloader and leave it running. Target pins
PB10 and PB12 must be at their idle levels: PB10 high or not driven, PB12 low or
not driven. The line handling is in test_hw_lines.py.
"""

import os

import pytest

from host.protocol import Board, seal
from host.serialport import Port

from hwboards import OBSERVER_PING, flash_observer, reply

pytestmark = pytest.mark.skipif(os.environ.get("BENCH_HW") != "1",
                                reason="set BENCH_HW=1 to use the connected boards")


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
    assert reply(observer, "PINS") == seal("P 1 0")


def test_board_request_checks_the_reply(observer):
    pins = Board(observer).request("PINS", r"P ([01]) ([01])", retries=2)
    assert pins.groups() == ("1", "0")
