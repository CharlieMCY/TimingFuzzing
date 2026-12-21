"""Tests of host.protocol, with a pseudo-terminal playing the board."""

import pytest

from host.protocol import (Board, BoardError, ChecksumError, UnexpectedReply, crc16, seal,
                           unseal)
from host.serialport import Port, PortTimeout

from fakes import fake_board

OBSERVER = {"PING": "O 1 f767 16000000 4", "PINS": "P 1 0"}


def line(text):
    """A reply as the board sends it."""
    return (seal(text) + "\n").encode()


def observer(request):
    """Replies of an idle observer."""
    return line(OBSERVER.get(request, "ERR 0 UNKNOWN"))


def script(*replies):
    """Answer the requests with these replies, in order."""
    queue = list(replies)
    return lambda request: queue.pop(0)


def test_crc16_check_value():
    assert crc16(b"123456789") == 0x29B1


def test_seal_matches_the_protocol_example():
    assert seal("O 1 f767 16000000 4") == "O 1 f767 16000000 4 *953A"


def test_unseal_returns_the_text():
    assert unseal("P 1 0 *F150") == "P 1 0"


@pytest.mark.parametrize("line", [
    "P 1 0",                  # no checksum
    "P 1 0 *f150",            # lower-case digits
    "P 1 0 *F15",             # checksum cut short
    "P 10 *F150",             # a byte lost
    "O 1 f767 400000 *E07F",  # a digit lost
])
def test_unseal_rejects_damaged_replies(line):
    with pytest.raises(ChecksumError):
        unseal(line)


def test_request_returns_the_match(board):
    board_fd, path = board
    with fake_board(board_fd, observer) as seen, Port(path, quiet=0.05) as port:
        match = Board(port).request("PING", r"O 1 (\w+) (\d+) (\d+)")
    assert match.groups() == ("f767", "16000000", "4")
    assert seen.requests == ["PING"]


def test_err_reply_raises_board_error(board):
    board_fd, path = board
    with fake_board(board_fd, script(line("ERR 13 STATE"))), Port(path, quiet=0.05) as port:
        with pytest.raises(BoardError) as info:
            Board(port).request("GET 13", r"D 13 .*")
    assert (info.value.round_id, info.value.reason) == (13, "STATE")


def test_unexpected_reply_raises(board):
    board_fd, path = board
    with fake_board(board_fd, script(line("A 11"))), Port(path, quiet=0.05) as port:
        with pytest.raises(UnexpectedReply):
            Board(port).request("PING", r"O 1 \w+ \d+")


def test_damaged_reply_raises_without_retries(board):
    board_fd, path = board
    with fake_board(board_fd, script(b"O 1 f767 400000 *E07F\n")), Port(path, quiet=0.05) as port:
        with pytest.raises(ChecksumError) as info:
            Board(port).request("PING", r"O 1 \w+ \d+")
    assert info.value.late == b""


def test_damaged_reply_is_sent_again_after_ctrl_c(board):
    board_fd, path = board
    answer = script(b"P 10 *F150\n", b"P 1 0 *F150\n")
    with fake_board(board_fd, answer) as seen, Port(path, quiet=0.05) as port:
        match = Board(port).request("PINS", r"P ([01]) ([01])", retries=1)
    assert match.groups() == ("1", "0")
    assert seen.received == b"PINS\n\x03\x03PINS\n"


def test_receive_error_is_sent_again(board):
    board_fd, path = board
    answer = script(line("ERR 0 RX_ERROR"), b"P 1 0 *F150\n")
    with fake_board(board_fd, answer) as seen, Port(path, quiet=0.05) as port:
        match = Board(port).request("PINS", r"P ([01]) ([01])", retries=1)
    assert match.groups() == ("1", "0")
    assert seen.requests == ["PINS", "PINS"]


def test_request_that_lost_its_lf_is_cancelled_and_sent_again(board):
    board_fd, path = board
    with fake_board(board_fd, observer, lose_eol=1) as seen, Port(path, quiet=0.05) as port:
        match = Board(port, timeout=0.3).request("PINS", r"P ([01]) ([01])", retries=1)
    assert match.groups() == ("1", "0")
    assert seen.requests == ["PINS"]  # not "PINSPINS"


def test_reply_without_lf_is_drained(board):
    board_fd, path = board
    answer = script(b"P 1 0 *F1", b"P 1 0 *F150\n")
    with fake_board(board_fd, answer), Port(path, quiet=0.05) as port:
        pins = Board(port, timeout=0.3)
        with pytest.raises(PortTimeout) as info:
            pins.request("PINS", r"P ([01]) ([01])")
        assert info.value.late == b"P 1 0 *F1"
        assert pins.request("PINS", r"P ([01]) ([01])").groups() == ("1", "0")
