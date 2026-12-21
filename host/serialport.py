"""Serial ports of the bench boards.

A USB serial bridge can hold output that a board printed while the port was
closed and deliver it after the next open (seen with the ST-LINK virtual COM
port), and NUL bytes can appear on the line around a target reset. Port
therefore discards everything that arrives until the line is quiet, both when
it opens and after a request fails, and builds lines without NUL and CR bytes.

A board can also hold a partial input line from before the session, which
would join the first request; `Port.cancel_line` makes the board drop it.
"""

from __future__ import annotations

import re
import time

import serial

BAUD, SHELL_BAUD = 921600, 115200
"""Control ports of both boards, and of the target while it runs the pin test of host/wirecheck.py."""

MAX_LINE = 4096
"""Longest accepted line in bytes, without its LF."""

SEND_LIMIT = 2.0
"""Longest time in seconds for a request to leave the host."""

CANCEL = b"\x03\x03"
"""Ctrl+C twice. Ctrl+C makes the board drop its partial input line; the
second one acts if the first only ends an unfinished escape sequence."""


class PortError(Exception):
    """A read did not produce the expected line."""

    def __init__(self, message: str, partial: bytes = b""):
        super().__init__(message)
        self.partial = partial
        """Bytes of an unfinished line."""
        self.skipped: list[str] = []
        """Complete lines that arrived before the error and did not match."""
        self.late = b""
        """Bytes discarded after a failed request."""


class PortTimeout(PortError):
    """No matching line arrived in time."""


class LineTooLong(PortError):
    """More than MAX_LINE bytes arrived without an LF."""


class PortStuck(PortError):
    """The serial bridge does not take data."""


class Port:
    """One serial port with line-based reads.

    Opening takes an exclusive lock on the port and discards stale input; the
    discarded bytes are kept in `discarded`.
    """

    def __init__(self, path: str, baud: int = BAUD, *, quiet: float = 0.2, limit: float = 2.0):
        self.path = path
        self.quiet = quiet
        self.limit = limit
        self._buf = bytearray()
        self._ser = serial.Serial(path, baud, timeout=0.02, write_timeout=SEND_LIMIT, exclusive=True)
        try:
            self.discarded = self.drain()
        except BaseException:
            self._ser.close()
            raise

    def __enter__(self) -> Port:
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()

    def close(self) -> None:
        self._ser.close()

    def drain(self) -> bytes:
        """Discard input until none has arrived for `quiet` seconds.

        Stops after `limit` seconds even if input keeps arriving. Returns the
        discarded bytes, including any unfinished line.
        """
        dropped = bytearray(self._buf)
        self._buf.clear()
        start = last = time.monotonic()
        while True:
            chunk = self._ser.read(4096)
            now = time.monotonic()
            if chunk:
                dropped += chunk
                last = now
            if now - last >= self.quiet or now - start >= self.limit:
                return bytes(dropped)

    def cancel_line(self, keys: bytes = CANCEL) -> bytes:
        """Make the board drop a partial input line, then discard its reply.

        Input that reached the board before this session stays in its line
        buffer and would join the next request. Returns the discarded output.
        """
        self._send(keys)
        return self.drain()

    def write_line(self, text: str, eol: bytes = b"\n") -> None:
        """Send `text` and `eol`. The bench protocol ends lines with LF."""
        self._send(text.encode("ascii") + eol)

    def _send(self, data: bytes) -> None:
        """Write `data` and wait until the serial bridge has taken it.

        A bridge can stop taking data (seen with the ST-LINK virtual COM port).
        Without a time limit, a write then waits forever once the kernel's
        buffer is full, and so does tcdrain, which pyserial's flush uses.
        """
        deadline = time.monotonic() + SEND_LIMIT
        try:
            self._ser.write(data)
            while self._ser.out_waiting:
                if time.monotonic() >= deadline:
                    raise serial.SerialTimeoutException
                time.sleep(0.0005)
        except serial.SerialTimeoutException:
            self._ser.reset_output_buffer()
            raise PortStuck(f"{self.path}: the serial bridge took no data for {SEND_LIMIT:.0f} s, "
                            "unplug the board and plug it in again") from None

    def read_line(self, timeout: float) -> str:
        """Return the next complete line without LF, CR and NUL bytes."""
        deadline = time.monotonic() + timeout
        while True:
            end = self._buf.find(b"\n", 0, MAX_LINE + 1)
            if end >= 0:
                raw = bytes(self._buf[:end])
                del self._buf[:end + 1]
                return raw.replace(b"\x00", b"").replace(b"\r", b"").decode("ascii", "replace")
            if len(self._buf) > MAX_LINE:
                raw = bytes(self._buf)
                self._buf.clear()
                raise LineTooLong(f"{self.path}: no LF in {len(raw)} bytes", raw)
            if time.monotonic() >= deadline:
                raise PortTimeout(f"{self.path}: no complete line in {timeout:.2f} s",
                                  bytes(self._buf))
            self._buf += self._ser.read(self._ser.in_waiting or 1)

    def wait_for(self, pattern: str, timeout: float) -> tuple[re.Match[str], list[str]]:
        """Read lines until one matches `pattern` (re.search).

        Returns the match and the lines read before it.
        """
        regex = re.compile(pattern)
        deadline = time.monotonic() + timeout
        skipped: list[str] = []
        while True:
            try:
                line = self.read_line(max(0.0, deadline - time.monotonic()))
            except PortError as exc:
                exc.skipped = skipped
                raise
            match = regex.search(line)
            if match:
                return match, skipped
            skipped.append(line)

    def request(self, text: str, pattern: str, timeout: float,
                eol: bytes = b"\n") -> tuple[re.Match[str], list[str]]:
        """Send one line, then wait for the line that matches `pattern`.

        After a failure the port is drained, so a late reply cannot be taken
        for the reply to the next request.
        """
        self.write_line(text, eol)
        try:
            return self.wait_for(pattern, timeout)
        except PortError as exc:
            exc.late = self.drain()
            raise
