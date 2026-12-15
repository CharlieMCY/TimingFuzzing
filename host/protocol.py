"""The bench control protocol of docs/protocol.md, on top of host.serialport.

Every reply ends with " *" and the CRC-16 of the text before it. A USB serial
bridge can drop bytes of a reply (seen with a CH340 in a virtual machine), so
a reply without a valid checksum counts as lost.
"""

from __future__ import annotations

import binascii
import re

from host.serialport import Port, PortError

SEAL = re.compile(r"(.*) \*([0-9A-F]{4})")


class ChecksumError(PortError):
    """A reply arrived without a valid checksum."""


class UnexpectedReply(PortError):
    """A reply with a valid checksum did not have the expected form."""


class BoardError(Exception):
    """The board answered ERR."""

    def __init__(self, reply: str):
        super().__init__(reply)
        fields = reply.split(" ")
        self.round_id = int(fields[1]) if len(fields) == 3 and fields[1].isdigit() else None
        """Round ID of the reply, 0 when the request had none or it was malformed."""
        self.reason = fields[2] if len(fields) == 3 else reply
        """RANGE, STATE, TOO_LONG, UNKNOWN or RX_ERROR."""


def crc16(data: bytes) -> int:
    """CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF."""
    return binascii.crc_hqx(data, 0xFFFF)


def seal(text: str) -> str:
    """Return a reply line as a board sends it, without the LF."""
    return f"{text} *{crc16(text.encode('ascii')):04X}"


def unseal(line: str) -> str:
    """Return the text of a reply line after checking its checksum."""
    match = SEAL.fullmatch(line)
    if match is None or crc16(match[1].encode("ascii", "replace")) != int(match[2], 16):
        raise ChecksumError(f"reply without a valid checksum: {line!r}")
    return match[1]


class Board:
    """A board that speaks the bench protocol on a serial port."""

    def __init__(self, port: Port, timeout: float = 2.0):
        self.port = port
        self.timeout = timeout

    def request(self, text: str, pattern: str, *, retries: int = 0,
                timeout: float | None = None) -> re.Match[str]:
        """Send one request; return the match of its reply text with `pattern`.

        The reply must be the next line and match the whole pattern. Raises
        BoardError for ERR, UnexpectedReply for another reply, and PortError
        when no valid reply arrives in time.

        After a PortError the board drops its partial input line (Ctrl+C) and
        the port is drained, so neither a leftover request nor a late reply
        spoils the next request. A request without a valid reply in time, or
        with ERR RX_ERROR, is sent again up to `retries` times: use retries
        only for requests that change nothing.
        """
        for attempt in range(retries + 1):
            last = attempt == retries
            self.port.write_line(text)
            try:
                reply = unseal(self.port.read_line(self.timeout if timeout is None else timeout))
            except PortError as exc:
                exc.late = self.port.cancel_line()
                if last:
                    raise
                continue
            if reply.startswith("ERR "):
                error = BoardError(reply)
                if error.reason == "RX_ERROR" and not last:
                    continue
                raise error
            match = re.fullmatch(pattern, reply)
            if match is None:
                raise UnexpectedReply(f"{self.port.path}: {text!r} got {reply!r}")
            return match
        raise AssertionError("unreachable")
