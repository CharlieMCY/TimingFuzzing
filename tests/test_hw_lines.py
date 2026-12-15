"""Line handling of docs/protocol.md on both bench boards.

Run with BENCH_HW=1 after `source ./env.sh`. The tests flash the observer and
target firmware (tests/hwboards.py) and leave them running.
"""

import os
import types

import pytest
import serial

from host.protocol import ChecksumError, seal, unseal
from host.serialport import Port, PortError

from hwboards import OBSERVER_PING, TARGET_PING, flash_observer, flash_target, reply

pytestmark = pytest.mark.skipif(os.environ.get("BENCH_HW") != "1",
                                reason="set BENCH_HW=1 to use the connected boards")

BOARDS = {"observer": ("OBS", flash_observer, OBSERVER_PING),
          "target": ("TGT", flash_target, TARGET_PING)}
UNKNOWN = seal("ERR 0 UNKNOWN")


@pytest.fixture(scope="module", params=sorted(BOARDS))
def board(request):
    env, flash, ping = BOARDS[request.param]
    flash()
    return types.SimpleNamespace(path=os.environ[env], ping=ping)


@pytest.fixture
def port(board):
    with Port(board.path, quiet=0.3) as port:
        assert port.cancel_line() == b""  # Ctrl+C gets no reply
        yield port


def test_cr_is_ignored(board, port):
    assert reply(port, "PI\rNG", eol=b"\r\n") == board.ping


def test_partial_request_spoils_the_next_one(port):
    port.write_line("XX", eol=b"")
    assert reply(port, "PING") == UNKNOWN


def test_ctrl_c_drops_the_partial_request(board, port):
    port.write_line("XX", eol=b"")
    assert port.cancel_line() == b""
    assert reply(port, "PING") == board.ping


def test_empty_line_gets_no_reply(board, port):
    port.write_line("")
    port.write_line("", eol=b"\r\n")
    assert port.drain() == b""
    assert reply(port, "PING") == board.ping


def test_request_length_limit(board, port):
    assert reply(port, "X" * 96) == UNKNOWN
    assert reply(port, "X" * 97) == seal("ERR 0 TOO_LONG")
    assert reply(port, "X" * 500) == seal("ERR 0 TOO_LONG")
    assert reply(port, "PING") == board.ping


@pytest.mark.parametrize("text", ["PONG", "ping", "PING 1", " PING", "PING ", "PING  PING",
                                  "PI\tNG", "PINSS", "MARK"])
def test_unknown_requests(port, text):
    assert reply(port, text) == UNKNOWN


def test_receive_error_is_reported_at_the_next_lf(board):
    with serial.Serial(board.path, 9600) as slow:  # framing errors at 115200
        slow.write(b"\x00\x00")
        slow.flush()
    with Port(board.path, quiet=0.3) as port:
        assert reply(port, "PING") == seal("ERR 0 RX_ERROR")
        assert reply(port, "PING") == board.ping


def test_overrun_is_reported_and_cleared(board, port):
    port.write_line("PING\n" * 50, eol=b"")  # arrives while replies go out
    texts, damaged = [], 0
    while True:
        try:
            line = port.read_line(1.0)
        except PortError:
            break
        try:
            texts.append(unseal(line))
        except ChecksumError:  # bytes lost on the USB side, not an overrun
            damaged += 1
    assert set(texts) <= {unseal(board.ping), "ERR 0 RX_ERROR"}
    assert "ERR 0 RX_ERROR" in texts
    assert len(texts) + damaged < 50
    assert port.cancel_line() == b""  # the burst can end in a damaged partial request
    assert reply(port, "PING") == board.ping
