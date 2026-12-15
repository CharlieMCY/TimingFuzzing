"""Tests of host.openocd, with a stand-in for the OpenOCD executable."""

import json
import os
import signal
import sys

import pytest

from host import openocd
from host.openocd import Probe

STAND_IN = """
import json, os, signal, sys, time
print(json.dumps({"argv": sys.argv[1:], "sid": os.getsid(0)}), flush=True)
mode = os.environ["STAND_IN_MODE"]
if mode == "exit":
    sys.exit(0)
signal.signal(signal.SIGINT, signal.SIG_IGN)  # as OpenOCD without a terminal
if mode == "server":
    def shutdown(signum, frame):
        print("shutdown command invoked", flush=True)
        signal.signal(signal.SIGTERM, signal.SIG_DFL)
        os.kill(os.getpid(), signal.SIGTERM)
    signal.signal(signal.SIGTERM, shutdown)
else:
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
while True:
    time.sleep(1)
"""

PROBE_ARGS = ["-s", "/scripts", "-f", "interface/stlink.cfg", "-c", "adapter serial SN1",
              "-c", "transport select hla_swd", "-f", "target/stm32l4x.cfg"]


@pytest.fixture
def ocd(tmp_path, monkeypatch):
    path = tmp_path / "openocd"
    path.write_text(f"#!{sys.executable}\n{STAND_IN}")
    path.chmod(0o755)
    monkeypatch.setenv("STAND_IN_MODE", "exit")
    return str(path)


def first_line(result):
    return json.loads(result.output.splitlines()[0])


def probe(ocd):
    return Probe(ocd=ocd, scripts="/scripts", serial="SN1", target_cfg="target/stm32l4x.cfg")


def test_reset_runs_the_target_reset_command(ocd):
    result = openocd.reset(probe(ocd))
    assert result.ok
    assert first_line(result)["argv"] == PROBE_ARGS + [
        "-c", "reset_config srst_only srst_nogate connect_assert_srst",
        "-c", "adapter srst pulse_width 20", "-c", "adapter srst delay 100",
        "-c", "adapter speed 1000", "-c", "init", "-c", "reset run", "-c", "shutdown"]


def test_flash_runs_the_target_flash_command(ocd):
    result = openocd.flash(probe(ocd), "/fw/zephyr.elf")
    assert result.ok
    assert first_line(result)["argv"] == PROBE_ARGS + [
        "-c", "reset_config none", "-c", "adapter speed 1000",
        "-c", "program {/fw/zephyr.elf} verify reset exit"]


def test_flash_refuses_braces_in_the_path(ocd):
    with pytest.raises(ValueError):
        openocd.flash(probe(ocd), "/fw/{x}.elf")


def test_openocd_runs_in_its_own_session(ocd):
    result = openocd.run([ocd], timeout=10)
    assert first_line(result)["sid"] != os.getsid(0)


def test_timeout_stops_openocd_with_sigterm(ocd, monkeypatch):
    monkeypatch.setenv("STAND_IN_MODE", "server")
    result = openocd.run([ocd], timeout=1.0)
    assert result.timed_out and not result.ok
    assert result.returncode == -signal.SIGTERM
    assert "shutdown command invoked" in result.output


def test_sigkill_follows_when_sigterm_is_ignored(ocd, monkeypatch):
    monkeypatch.setenv("STAND_IN_MODE", "stuck")
    result = openocd.run([ocd], timeout=1.0, grace=0.5)
    assert result.timed_out
    assert result.returncode == -signal.SIGKILL
