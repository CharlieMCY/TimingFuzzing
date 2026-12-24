"""Shared fixtures."""

import os
import tty

import pytest

from host.contracts import CONTRACTS

from samples import HAL, UART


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


@pytest.fixture(autouse=True, scope="session")
def fixed_contracts():
    """The two drivers of the tests have the contracts of tests/samples.py."""
    written = dict(CONTRACTS)
    CONTRACTS.update({"zephyr-uart-tx": UART, "hal-uart-tx": HAL})
    yield
    CONTRACTS.clear()
    CONTRACTS.update(written)
