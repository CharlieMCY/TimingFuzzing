"""Shared fixtures."""

import os
import tty

import pytest


@pytest.fixture
def board():
    """Yield (board_fd, port_path) of a pseudo-terminal playing a board.

    Bytes written to board_fd arrive at the port.
    """
    board_fd, port_fd = os.openpty()
    tty.setraw(port_fd)
    yield board_fd, os.ttyname(port_fd)
    os.close(board_fd)
    os.close(port_fd)
