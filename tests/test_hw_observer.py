"""Checks of the observer firmware on the connected bench.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the observer image
(OBS_IMAGE, default build/$CHIP/observer.bin) through the ROM bootloader with
obs_stm32flash and leave it running. Target pins PB10 and PB12 must not drive
the observer inputs.
"""

import os
import subprocess

import pytest
import serial

from host.protocol import Board, ChecksumError, seal, unseal
from host.serialport import Port, PortError

pytestmark = pytest.mark.skipif(os.environ.get("BENCH_HW") != "1",
                                reason="set BENCH_HW=1 to use the connected boards")

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CHIP = os.environ.get("CHIP", "f767")
IMAGE = os.environ.get("OBS_IMAGE",
                       os.path.join(os.environ.get("OUT", "build"), CHIP, "observer.bin"))
PING = seal(f"O 1 {CHIP} 4000000")
IDLE = seal("P 1 0")
UNKNOWN = seal("ERR 0 UNKNOWN")


@pytest.fixture(scope="module")
def flashed():
    done = subprocess.run(["bash", "-c", 'source ./env.sh >/dev/null && obs_stm32flash -w "$1" -v',
                           "bash", IMAGE], cwd=REPO, capture_output=True, text=True, timeout=300)
    assert done.returncode == 0, done.stdout + done.stderr


@pytest.fixture
def observer(flashed):
    with Port(os.environ["OBS"], quiet=0.3) as port:
        assert port.cancel_line() == b""  # Ctrl+C gets no reply
        yield port


def reply(port, text, eol=b"\n"):
    """Send one request and return its reply line; no other line may follow."""
    port.write_line(text, eol)
    line = port.read_line(2.0)
    assert port.drain() == b""
    return line


def test_ping_and_pins(observer):
    assert reply(observer, "PING") == PING
    assert reply(observer, "PINS") == IDLE


def test_cr_is_ignored(observer):
    assert reply(observer, "PI\rNG", eol=b"\r\n") == PING


def test_partial_request_spoils_the_next_one(observer):
    observer.write_line("XX", eol=b"")
    assert reply(observer, "PING") == UNKNOWN


def test_ctrl_c_drops_the_partial_request(observer):
    observer.write_line("XX", eol=b"")
    assert observer.cancel_line() == b""
    assert reply(observer, "PING") == PING


def test_empty_line_gets_no_reply(observer):
    observer.write_line("")
    observer.write_line("", eol=b"\r\n")
    assert observer.drain() == b""
    assert reply(observer, "PING") == PING


def test_request_length_limit(observer):
    assert reply(observer, "X" * 96) == UNKNOWN
    assert reply(observer, "X" * 97) == seal("ERR 0 TOO_LONG")
    assert reply(observer, "X" * 500) == seal("ERR 0 TOO_LONG")
    assert reply(observer, "PING") == PING


@pytest.mark.parametrize("text", ["PONG", "ping", "PING 1", " PING", "PING ", "PINSS"])
def test_unknown_requests(observer, text):
    assert reply(observer, text) == UNKNOWN


def test_receive_error_is_reported_at_the_next_lf(flashed):
    with serial.Serial(os.environ["OBS"], 9600) as slow:  # framing errors at 115200
        slow.write(b"\x00\x00")
        slow.flush()
    with Port(os.environ["OBS"], quiet=0.3) as port:
        assert reply(port, "PING") == seal("ERR 0 RX_ERROR")
        assert reply(port, "PING") == PING


def test_overrun_is_reported_and_cleared(observer):
    observer.write_line("PING\n" * 50, eol=b"")  # arrives while replies go out
    texts, damaged = [], 0
    while True:
        try:
            line = observer.read_line(1.0)
        except PortError:
            break
        try:
            texts.append(unseal(line))
        except ChecksumError:  # bytes lost on the USB side, not an overrun
            damaged += 1
    assert set(texts) <= {f"O 1 {CHIP} 4000000", "ERR 0 RX_ERROR"}
    assert "ERR 0 RX_ERROR" in texts
    assert len(texts) + damaged < 50
    assert observer.cancel_line() == b""  # the burst can end in a damaged partial request
    assert reply(observer, "PING") == PING


def test_board_request_checks_the_reply(observer):
    pins = Board(observer).request("PINS", r"P ([01]) ([01])", retries=2)
    assert pins.groups() == ("1", "0")
