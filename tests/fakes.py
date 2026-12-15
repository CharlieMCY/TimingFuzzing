"""Stand-ins for boards on the board side of a pseudo-terminal."""

import contextlib
import os
import select
import threading
import types


@contextlib.contextmanager
def fake_board(fd, answer, eol=b"\n", lose_eol=0):
    """Play a board on the board side of the pseudo-terminal.

    Each complete request line, without `eol`, is answered with answer(line);
    Ctrl+C drops the partial line. The first `lose_eol` line ends are lost.
    Yields an object with the requests and all received bytes.
    """
    seen = types.SimpleNamespace(requests=[], received=b"")
    stop = threading.Event()

    def run():
        line, lost = b"", 0
        while not stop.is_set():
            if not select.select([fd], [], [], 0.02)[0]:
                continue
            chunk = os.read(fd, 256)
            seen.received += chunk
            for byte in chunk:
                if byte == 0x03:
                    line = b""
                elif byte != eol[0]:
                    line += bytes([byte])
                elif lost < lose_eol:
                    lost += 1
                else:
                    seen.requests.append(line.decode())
                    line = b""
                    os.write(fd, answer(seen.requests[-1]))

    thread = threading.Thread(target=run, daemon=True)
    thread.start()
    try:
        yield seen
    finally:
        stop.set()
        thread.join(1.0)
