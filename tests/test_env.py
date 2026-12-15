"""Tests of the commands that env.sh defines."""

import json
import os
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def test_obs_stm32flash_arguments(tmp_path):
    stand_in = tmp_path / "stm32flash"
    stand_in.write_text(f"#!{sys.executable}\nimport json, sys\nprint(json.dumps(sys.argv[1:]))\n")
    stand_in.chmod(0o755)
    script = ('source ./env.sh >/dev/null 2>&1; PATH="$1:$PATH"; '
              "OBS=/dev/serial/by-path/obs; OBS_GPIO='-dtr&rts,dtr,:-dtr&rts,-rts'; "
              'obs_stm32flash -w observer.bin -v')
    done = subprocess.run(["bash", "-c", script, "bash", str(tmp_path)], cwd=REPO,
                          capture_output=True, text=True, timeout=30)
    assert json.loads(done.stdout.splitlines()[0]) == [
        "-b", "57600", "-i", "-dtr&rts,dtr,:-dtr&rts,-rts",
        "-w", "observer.bin", "-v", "/dev/serial/by-path/obs"]
