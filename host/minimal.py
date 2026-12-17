"""Show a problem with nothing but the driver: no Zephyr, no bench firmware (README Section 5.4).

    python -m host.minimal <build>...          for example usart-1.13.6 usart-1.13.6.p1

Flashes a build of firmware/minimal and waits for its 8000 rounds: start, abort after a
gap, abort again, next start. It prints each course of events with its number of rounds
and its gaps in CPU cycles.

Letters: T complete, A aborted, E error, O other callback, S the main program was blocked
for 100 ms. The comma stands for the second abort, | for the next start.
"""

from __future__ import annotations

import argparse
import os
import struct
import tempfile
import time

from host import openocd
from host.openocd import Probe
from host.sweep import ranges

RAM = 0x20000000
ROUNDS = 8000
HEAD, ROUND = struct.Struct("<II"), struct.Struct("<8sBBBB")
STATUS = ["HAL_OK", "HAL_ERROR", "HAL_BUSY", "HAL_TIMEOUT"]


def read(probe: Probe, size: int) -> bytes:
    """Read the start of the RAM while the program runs."""
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "ram.bin")
        result = openocd.run(probe.base_args() + ["-c", "init", "-c", f"dump_image {path} {RAM:#x} {size}",
                                                  "-c", "shutdown"], 60)
        if not result.ok:
            raise SystemExit(result.output)
        with open(path, "rb") as file:
            return file.read()


def courses(data: bytes) -> dict[tuple[str, str, str, str], list[int]]:
    """(letters, status of the abort, of the second abort, of the next start) -> gaps."""
    first, done = HEAD.unpack_from(data)
    found: dict[tuple[str, str, str, str], list[int]] = {}
    for i in range(done):
        letters, count, *status = ROUND.unpack_from(data, HEAD.size + i * ROUND.size)
        found.setdefault((letters[:count].decode(), *(STATUS[s] for s in status)), []).append(first + i)
    return found


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("build", nargs="+", help="name of a build without `minimal-`, for example usart-1.13.6")
    args = parser.parse_args()
    for build in args.build:
        result = openocd.flash(Probe.from_env("TGT"), os.path.join(os.environ["OUT"], f"minimal-{build}", "minimal.hex"))
        if not result.ok:
            raise SystemExit(result.output)
        probe, start = Probe.from_env("TGT", srst=False), time.monotonic()
        while HEAD.unpack(read(probe, HEAD.size))[1] < ROUNDS:
            if time.monotonic() - start > 300:
                raise SystemExit(f"{build}: not finished after 5 minutes")
            time.sleep(2)
        print(f"{build}\n  {'Letters':10}{'Abort':11}{'Abort again':13}{'Next start':12}{'Rounds':8}Gaps")
        for (letters, *status), gaps in courses(read(probe, HEAD.size + ROUNDS * ROUND.size)).items():
            text = ranges(gaps, 1)
            print(f"  {letters:10}{status[0]:11}{status[1]:13}{status[2]:12}{len(gaps):<8}"
                  f"{text if len(text) < 60 else text[:56] + ' ...'}", flush=True)


if __name__ == "__main__":
    main()
