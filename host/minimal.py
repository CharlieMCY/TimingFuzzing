"""Run a minimal program on the target and print what it writes (README Section 5.4).

    python -m host.minimal <build>...          for example hal-uart-tx-head hal-uart-tx-head.p1

Flashes $OUT/minimal-<build>/image.hex and prints the lines that the program writes to
its console, the serial port of the target at 115200 baud, up to the line `done`.
"""

from __future__ import annotations

import argparse
import os

from host import openocd
from host.openocd import Probe
from host.serialport import SHELL_BAUD, Port, PortTimeout

DONE = "done"
"""Last line of every minimal program."""


def lines(port, wait: float) -> list[str]:
    """The lines of a program up to `done`. `wait`: longest time without a line, in seconds.
    A program writes an empty line before its own lines and none among them; what comes
    before that line is what the pin shows while the chip starts, or what its framework writes."""
    found = []
    while True:
        line = port.read_line(wait)
        if line == DONE:
            return found
        if line:
            found.append(line)
        else:
            found = []


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("build", nargs="+", help="name of a build without `minimal-`, for example hal-uart-tx-head")
    parser.add_argument("--wait", type=float, default=120, help="longest time without a line, in seconds")
    args = parser.parse_args()
    for build in args.build:
        with Port(os.environ["TGT"], SHELL_BAUD) as port:      # open before the program starts
            result = openocd.flash(Probe.from_env("TGT"), os.path.join(os.environ["OUT"], f"minimal-{build}", "image.hex"))
            if not result.ok:
                raise SystemExit(result.output)
            print(build)
            try:
                for line in lines(port, args.wait):
                    print("  " + line, flush=True)
            except PortTimeout as error:
                raise SystemExit(f"{build}: no `{DONE}` from the program, {error}\n{error.partial.decode('ascii', 'replace')}")


if __name__ == "__main__":
    main()
