"""Tests of the firmware protocol code (firmware/common/proto.c), built for the
host with gcc and loaded with ctypes."""

import binascii
import ctypes
import os
import subprocess

import pytest

from host.protocol import seal, unseal

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COMMON = os.path.join(REPO, "firmware", "common")
RX_BYTE, RX_ERROR = 1, 2
NUMBER_OK, NUMBER_RANGE, NUMBER_FORM = 0, 1, 2
UINT32_MAX = 2**32 - 1


class Proto:
    """The protocol code with a receive side and a reply side."""

    def __init__(self, lib):
        self.lib = lib
        lib.shim_fields.restype = ctypes.c_char_p
        lib.shim_take.restype = ctypes.c_size_t
        lib.shim_take.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
        lib.proto_crc.restype = ctypes.c_uint16
        lib.proto_crc.argtypes = [ctypes.c_uint16, ctypes.c_uint8]
        lib.proto_number.argtypes = [ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32,
                                     ctypes.POINTER(ctypes.c_uint32)]
        lib.proto_u32.argtypes = [ctypes.c_uint32]
        lib.proto_i32.argtypes = [ctypes.c_int32]
        lib.proto_text.argtypes = [ctypes.c_char_p]
        lib.proto_reply.argtypes = [ctypes.c_char_p]
        lib.proto_error.argtypes = [ctypes.c_uint32, ctypes.c_char_p]
        self.take()

    def receive(self, data, flags=RX_BYTE):
        """Feed bytes as received; returns the field lists of complete requests."""
        requests = []
        for byte in data:
            if self.lib.shim_feed(flags, byte):
                requests.append(self.lib.shim_fields().decode().split("|"))
        return requests

    def take(self):
        """Bytes sent since the last call."""
        buf = ctypes.create_string_buffer(8192)
        length = self.lib.shim_take(buf, len(buf))
        return buf.raw[:length]

    def number(self, text, low, high):
        value = ctypes.c_uint32(0xDEADBEEF)
        result = self.lib.proto_number(text.encode(), low, high, ctypes.byref(value))
        return result, value.value


@pytest.fixture(scope="module")
def proto(tmp_path_factory):
    lib = tmp_path_factory.mktemp("proto") / "libproto.so"
    subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-fPIC", "-shared",
                    "-fsanitize=undefined", "-fno-sanitize-recover=all", "-I", COMMON,
                    os.path.join(COMMON, "proto.c"), os.path.join(REPO, "tests", "proto_shim.c"),
                    "-o", str(lib)], check=True)
    return Proto(ctypes.CDLL(str(lib)))


@pytest.fixture
def board(proto):
    """The protocol code with no partial request and no pending output."""
    proto.receive(b"\x03")
    proto.take()
    return proto


def sealed(text):
    return (seal(text) + "\n").encode()


def test_crc_check_value_and_host_crc(proto):
    def crc(data):
        value = 0xFFFF
        for byte in data:
            value = proto.lib.proto_crc(value, byte)
        return value

    assert crc(b"123456789") == 0x29B1
    data = bytes(range(256)) * 3
    assert crc(data) == binascii.crc_hqx(data, 0xFFFF)


def test_reply_carries_the_host_checksum(board):
    board.lib.proto_reply(b"O 1 f767 16000000 4")
    assert board.take() == b"O 1 f767 16000000 4 *953A\n"


def test_numbers_in_replies(board):
    lib = board.lib
    lib.proto_begin()
    for value in (0, 7, 80000000, UINT32_MAX):
        lib.proto_u32(value)
        lib.proto_text(b" ")
    for value in (-16, -(2**31), 2**31 - 1):
        lib.proto_i32(value)
        lib.proto_text(b" ")
    lib.proto_text(b"NA")
    lib.proto_end()
    assert unseal(board.take().decode().rstrip("\n")) == \
        "0 7 80000000 4294967295 -16 -2147483648 2147483647 NA"


def test_error_reply(board):
    board.lib.proto_error(2147483647, b"RANGE")
    assert board.take() == sealed("ERR 2147483647 RANGE")


def test_request_fields(board):
    assert board.receive(b"RUN 13 8 115200 0\n") == [["RUN", "13", "8", "115200", "0"]]
    assert board.take() == b""


def test_cr_is_ignored(board):
    assert board.receive(b"PI\rNG\r\n") == [["PING"]]


def test_ctrl_c_drops_the_partial_request(board):
    assert board.receive(b"XX\x03PING\n") == [["PING"]]
    assert board.take() == b""


def test_empty_lines_get_no_reply(board):
    assert board.receive(b"\n\r\n\n") == []
    assert board.take() == b""


def test_request_length_limit(board):
    assert board.receive(b"X" * 320 + b"\n") == [["X" * 320]]
    assert board.receive(b"X" * 321 + b"\n") == []
    assert board.take() == sealed("ERR 0 TOO_LONG")
    assert board.receive(b"X" * 500 + b"\nPING\n") == [["PING"]]
    assert board.take() == sealed("ERR 0 TOO_LONG")


def test_eight_fields_at_most(board):
    assert board.receive(b"A B C D E F G H\n") == [list("ABCDEFGH")]
    assert board.receive(b"A B C D E F G H I\n") == []
    assert board.take() == sealed("ERR 0 UNKNOWN")


@pytest.mark.parametrize("text", [b" PING", b"PING ", b"PING  1", b"PI\x00NG", b"PING\x00",
                                  b"PI\tNG", b"PING\x7f", b"\xffPING", b" "])
def test_malformed_requests(board, text):
    assert board.receive(text + b"\n") == []
    assert board.take() == sealed("ERR 0 UNKNOWN")


def test_receive_error_is_reported_at_the_next_lf(board):
    assert board.receive(b"PI") == []
    assert board.receive(b"\n", RX_BYTE | RX_ERROR) == []  # a damaged byte is only data
    assert board.receive(b"NG\n") == []
    assert board.take() == sealed("ERR 0 RX_ERROR")
    assert board.receive(b"PING\n") == [["PING"]]


def test_receive_error_without_a_byte(board):
    board.lib.shim_feed(RX_ERROR, 0)
    assert board.receive(b"\n") == []
    assert board.take() == sealed("ERR 0 RX_ERROR")


def test_ctrl_c_clears_a_receive_error(board):
    board.lib.shim_feed(RX_ERROR, 0)
    assert board.receive(b"\x03PING\n") == [["PING"]]
    assert board.take() == b""


def test_receive_error_beats_too_long(board):
    board.receive(b"X" * 100)
    board.lib.shim_feed(RX_ERROR, 0)
    board.receive(b"\n")
    assert board.take() == sealed("ERR 0 RX_ERROR")


@pytest.mark.parametrize("text, low, high, result, value", [
    ("0", 0, 1, NUMBER_OK, 0),
    ("1", 0, 1, NUMBER_OK, 1),
    ("01", 0, 1, NUMBER_OK, 1),
    ("2", 0, 1, NUMBER_RANGE, None),
    ("0", 1, 2147483647, NUMBER_RANGE, None),
    ("2147483647", 1, 2147483647, NUMBER_OK, 2147483647),
    ("2147483648", 1, 2147483647, NUMBER_RANGE, None),
    ("4294967295", 0, UINT32_MAX, NUMBER_OK, UINT32_MAX),
    ("4294967296", 0, UINT32_MAX, NUMBER_RANGE, None),
    ("99999999999999999999", 0, UINT32_MAX, NUMBER_RANGE, None),
    ("-1", 0, 1, NUMBER_FORM, None),
    ("+1", 0, 1, NUMBER_FORM, None),
    ("1a", 0, 1, NUMBER_FORM, None),
    ("", 0, 1, NUMBER_FORM, None),
])
def test_numbers_in_requests(proto, text, low, high, result, value):
    got, stored = proto.number(text, low, high)
    assert got == result
    assert stored == (value if result == NUMBER_OK else 0xDEADBEEF)


@pytest.mark.parametrize("field, word, same", [
    (b"PING", b"PING", 1), (b"PING", b"PINGS", 0), (b"PINGS", b"PING", 0), (b"", b"", 1),
    (b"ping", b"PING", 0),
])
def test_is(proto, field, word, same):
    assert proto.lib.proto_is(field, word) == same
