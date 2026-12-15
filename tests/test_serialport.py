"""Tests of host.serialport, with a pseudo-terminal playing the board."""

import os
import threading
import tty

import pytest
import serial

from host.serialport import CANCEL, MAX_LINE, LineTooLong, Port, PortTimeout


@pytest.fixture
def board():
    """Yield (board_fd, port_path). Bytes written to board_fd arrive at the port."""
    board_fd, port_fd = os.openpty()
    tty.setraw(port_fd)
    yield board_fd, os.ttyname(port_fd)
    os.close(board_fd)
    os.close(port_fd)


def test_open_discards_output_that_arrives_right_after(board):
    board_fd, path = board
    # pyserial flushes the kernel input buffer on open. A USB bridge delivers
    # the output it held after that, so the stand-in sends it 0.1 s later.
    held = threading.Timer(0.1, os.write, (board_fd, b"*** Booting ***\r\nHello Wo\x00rld"))
    held.start()
    with Port(path, quiet=0.4) as port:
        held.join()
        assert port.discarded == b"*** Booting ***\r\nHello Wo\x00rld"
        os.write(board_fd, b"T 1 fixed 80000000\n")
        assert port.read_line(1.0) == "T 1 fixed 80000000"


def test_lines_drop_nul_and_cr(board):
    board_fd, path = board
    with Port(path, quiet=0.05) as port:
        os.write(board_fd, b"\x00\x00*** Booting Zephyr OS ***\r\nHello World!\r\n")
        assert port.read_line(1.0) == "*** Booting Zephyr OS ***"
        assert port.read_line(1.0) == "Hello World!"


def test_unfinished_line_times_out_with_its_bytes(board):
    board_fd, path = board
    with Port(path, quiet=0.05) as port:
        os.write(board_fd, b"R 13 8 1152")
        with pytest.raises(PortTimeout) as info:
            port.read_line(0.2)
        assert info.value.partial == b"R 13 8 1152"


def test_overlong_line_is_rejected(board):
    board_fd, path = board
    with Port(path, quiet=0.05) as port:
        writer = threading.Thread(target=os.write, args=(board_fd, b"x" * (MAX_LINE + 10)))
        writer.start()
        with pytest.raises(LineTooLong) as info:
            port.read_line(5.0)
        writer.join()
        assert len(info.value.partial) > MAX_LINE


def test_wait_for_returns_the_lines_it_skipped(board):
    board_fd, path = board
    with Port(path, quiet=0.05) as port:
        os.write(board_fd, b"BOOT_OK fixed 1 0\nOK\nT 1 fixed 80000000\n")
        match, skipped = port.wait_for(r"^T (\d+) ", 1.0)
        assert match.group(1) == "1"
        assert skipped == ["BOOT_OK fixed 1 0", "OK"]


def test_late_reply_is_drained_after_a_timeout(board):
    board_fd, path = board
    with Port(path, quiet=0.5) as port:
        late = threading.Timer(0.4, os.write, (board_fd, b"T 1 fixed 80000000\n"))
        late.start()
        with pytest.raises(PortTimeout) as info:
            port.request("PING", r"^T ", timeout=0.2)
        late.join()
        assert info.value.late == b"T 1 fixed 80000000\n"
        assert os.read(board_fd, 64) == b"PING\n"

        reply = threading.Timer(0.1, os.write, (board_fd, b"OK\n"))
        reply.start()
        match, skipped = port.request("MARK 1", r"^OK$", timeout=1.0)
        reply.join()
        assert skipped == []
        assert os.read(board_fd, 64) == b"MARK 1\n"


def test_cancel_line_sends_ctrl_c_and_discards_the_reply(board):
    board_fd, path = board
    with Port(path, quiet=0.3) as port:
        prompt = threading.Timer(0.1, os.write, (board_fd, b"\r\nuart:~$ "))
        prompt.start()
        assert port.cancel_line() == b"\r\nuart:~$ "
        prompt.join()
        assert os.read(board_fd, 64) == CANCEL == b"\x03\x03"
        os.write(board_fd, b"T 1 fixed 80000000\n")
        assert port.read_line(1.0) == "T 1 fixed 80000000"


def test_second_open_is_refused(board):
    _, path = board
    with Port(path, quiet=0.05):
        with pytest.raises(serial.SerialException):
            Port(path, quiet=0.05)
