"""OpenOCD calls of the bench host.

Each call runs one OpenOCD command line to completion. OpenOCD runs in its own
session, so Ctrl+C in the host terminal does not cut a flash short. Without a
controlling terminal OpenOCD ignores SIGINT, so a call that exceeds its
timeout is stopped with SIGTERM, on which OpenOCD runs its shutdown, and with
SIGKILL if it is still running after a grace period.
"""

from __future__ import annotations

import os
import signal
import subprocess
from dataclasses import dataclass


@dataclass(frozen=True)
class Probe:
    """An ST-LINK probe and the chip behind it."""

    ocd: str
    """OpenOCD executable."""
    scripts: str
    """OpenOCD script directory."""
    serial: str
    """Probe serial number."""
    target_cfg: str
    """OpenOCD target configuration, for example target/stm32l4x.cfg."""

    @classmethod
    def from_env(cls, prefix: str = "TGT") -> Probe:
        """Build from OCD, OPENOCD_SCRIPTS, <prefix>_SN and <prefix>_CFG."""
        env = os.environ
        return cls(env["OCD"], env["OPENOCD_SCRIPTS"], env[f"{prefix}_SN"], env[f"{prefix}_CFG"])

    def base_args(self) -> list[str]:
        """OpenOCD arguments that select this probe and its chip."""
        return [self.ocd, "-s", self.scripts, "-f", "interface/stlink.cfg",
                "-c", f"adapter serial {self.serial}", "-c", "transport select hla_swd",
                "-f", self.target_cfg]


@dataclass(frozen=True)
class Result:
    """Outcome of one OpenOCD call."""

    args: list[str]
    returncode: int
    output: str
    timed_out: bool

    @property
    def ok(self) -> bool:
        return self.returncode == 0 and not self.timed_out


def run(args: list[str], timeout: float, grace: float = 5.0) -> Result:
    """Run OpenOCD with `args` and return its exit status and output."""
    proc = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, start_new_session=True)
    try:
        output, _ = proc.communicate(timeout=timeout)
        return Result(args, proc.returncode, output, False)
    except subprocess.TimeoutExpired:
        output = _stop(proc, grace)
        return Result(args, proc.returncode, output, True)
    except BaseException:
        _stop(proc, grace)
        raise


def _stop(proc: subprocess.Popen[str], grace: float) -> str:
    proc.send_signal(signal.SIGTERM)
    try:
        output, _ = proc.communicate(timeout=grace)
    except subprocess.TimeoutExpired:
        proc.kill()
        output, _ = proc.communicate()
    return output


def reset(probe: Probe, timeout: float = 15.0) -> Result:
    """Pulse NRST through the probe and let the target run (README target reset command)."""
    return run(probe.base_args() + [
        "-c", "reset_config srst_only srst_nogate connect_assert_srst",
        "-c", "adapter srst pulse_width 20", "-c", "adapter srst delay 100",
        "-c", "adapter speed 1000", "-c", "init", "-c", "reset run", "-c", "shutdown",
    ], timeout)


def flash(probe: Probe, image: str, timeout: float = 120.0) -> Result:
    """Program and verify an ELF or HEX image, then reset (README target flash command)."""
    if "{" in image or "}" in image:
        raise ValueError(f"braces are not allowed in the image path: {image}")
    return run(probe.base_args() + [
        "-c", "reset_config none", "-c", "adapter speed 1000",
        "-c", f"program {{{image}}} verify reset exit",
    ], timeout)
