"""Tests of the core of the target firmware (firmware/target/core/core.c), built
for the host with gcc and loaded with ctypes. tests/core/shim.c stands for the
board: the cycle counter goes on by one with each reading, and interrupts come
at chosen cycles."""

import ctypes
import os
import shutil
import subprocess

import pytest

from host.protocol import unseal

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORE = os.path.join(REPO, "firmware", "target", "core")
COMMON = os.path.join(REPO, "firmware", "common")
SHIM = os.path.join(REPO, "tests", "core")
NOT_MADE = -2**31


@pytest.fixture(scope="module")
def lib(tmp_path_factory):
    folder = tmp_path_factory.mktemp("core")
    for name in ("core.c", "adapter.h", "control.h"):
        shutil.copy(os.path.join(CORE, name), folder)
    for name in ("probe.h", "shim.c"):
        shutil.copy(os.path.join(SHIM, name), folder)
    library = folder / "core.so"
    subprocess.run(["gcc", "-shared", "-fPIC", "-O1", "-Wall", "-Wextra", "-Werror", '-DLAB_BUILD="test"', "-I", COMMON,
                    str(folder / "core.c"), str(folder / "shim.c"), os.path.join(COMMON, "proto.c"), "-o", str(library)],
                   check=True)
    loaded = ctypes.CDLL(str(library))
    loaded.shim_run.restype = loaded.shim_log.restype = ctypes.c_char_p
    loaded.shim_run.argtypes = [ctypes.c_char_p]
    loaded.shim_event.argtypes = [ctypes.c_uint32, ctypes.c_char_p, ctypes.c_int, ctypes.c_int32, ctypes.c_int]
    loaded.shim_result.argtypes = [ctypes.c_uint, ctypes.c_int32]
    return loaded


class Core:
    """The core after a start, with the events and the return values of a test."""

    def __init__(self, lib, init=0, speed=0):
        self.lib, self.names = lib, []
        lib.shim_reset(init, speed)

    def event(self, at, name, call=-1, amount=-1, also=False):
        self.names.append(ctypes.c_char_p(name.encode()))          # stays valid
        self.lib.shim_event(at, self.names[-1], call, amount, also)

    def run(self, *requests):
        """The replies to the requests, without their checksums."""
        sent = self.lib.shim_run("".join(request + "\n" for request in requests).encode()).decode()
        return [unseal(line) for line in sent.splitlines()]

    def round(self, steps, wait=50, speed=1000):
        """The calls (entry, width, return, width, callback, value) and the notifications of one round."""
        lines = self.run(f"SPEED {speed}", f"RUN 7 {wait} {steps}")
        assert lines[0] == f"S {speed}", lines
        head = lines.pop(1).split()
        assert head[:2] == ["R", "7"] and len(lines) == 1 + int(head[3]), lines
        calls = [[None if word == "-" else int(word) for word in head[5 + 6 * i:11 + 6 * i]] for i in range(int(head[2]))]
        notes = []
        for line in lines[1:]:
            _, number, time, request, amount, name = line.split(" ", 5)
            assert number == "7"
            notes.append((int(time), None if request == "-" else int(request), None if amount == "-" else int(amount), name))
        return calls, notes, int(head[4])

    def log(self, kind):
        return [[int(word) for word in line.split()[1:]] for line in self.lib.shim_log().decode().splitlines()
                if line.startswith(kind)]


def test_ping(lib):
    assert Core(lib).run("PING") == ["T 2 test 80000000"]


def test_calls_of_the_main_program_come_at_their_gaps_with_their_data(lib):
    core = Core(lib)
    calls, notes, lost = core.round("0:8:17:100:0:0,1:0:0:300:0:0,0:256:255:40:0:0")
    assert (notes, lost) == ([], 0) and [call[4:] for call in calls] == [[0, 0]] * 3
    assert core.log("call") == [[8, 17, 17, 0], [0, 0, 0, 0], [256, 255, 255, 0]]
    assert core.log("speed") == [[1000]] and core.log("round") == [[0]]             # before the first call
    edges = core.log("edge")
    assert [level for level, _ in edges] == [1, 0] * 3                  # the marker changes at each entry and return
    start = edges[0][1] - calls[0][0]
    assert [time - start for _, time in edges] == [time for call in calls for time in (call[0], call[2])]
    assert all(call[1] == call[3] == 3 for call in calls)
    last = 0
    for (entry, _, back, width, _, _), gap in zip(calls, (100, 300, 40)):
        assert gap <= entry - last <= gap + 3
        last = back + width


def test_interrupts_are_masked_for_the_end_of_the_gap_and_during_the_call(lib):
    core = Core(lib)
    core.event(180, "tick")                         # in the masked part of the gap
    core.event(190, "tock")
    calls, notes, _ = core.round("0:4:1:100:0:0,0:4:2:100:60:0")
    assert core.log("call") == [[4, 1, 1, 0], [4, 2, 2, 1]]
    after = calls[1][2] + calls[1][3]
    assert [name for _, _, _, name in notes] == ["tick", "tock"] and all(after <= time <= after + 3 for time, _, _, _ in notes)
    core = Core(lib)
    core.event(130, "tick")                         # before the masked part
    assert core.round("0:4:1:100:0:0,0:4:2:100:60:0")[1][0][0] < 150


def test_a_notification_is_stored_with_its_name_its_request_and_its_amount(lib):
    core = Core(lib)
    core.event(200, "spi_callback_t == 0", call=1, amount=8)
    core.event(210, "signal")
    core.event(220, "HAL_SMARTCARD_AbortTransmitCpltCallback", call=0, amount=0)
    calls, notes, lost = core.round("0:4:1:20:0:0,0:8:2:20:0:0", wait=300)
    assert lost == 0 and [note[1:] for note in notes] == [(1, 8, "spi_callback_t == 0"), (None, None, "signal"),
                                                          (0, 0, "HAL_SMARTCARD_AbortTransmitCpltCallback")]
    assert [200 <= time <= 203 for time, _, _, _ in notes][0] and notes[0][0] < notes[1][0] < notes[2][0]


def test_one_callback_can_tell_several_things(lib):
    core = Core(lib)
    core.event(100, "first", also=True)
    core.event(100, "second")
    _, notes, _ = core.round("0:4:1:20:0:0", wait=200)
    assert [name for _, _, _, name in notes] == ["first", "second"] and notes[1][0] - notes[0][0] <= 2


def test_a_call_is_made_in_the_callback_that_follows_the_entry_of_the_call_before(lib):
    core = Core(lib)
    core.event(400, "done", call=0, amount=4)
    calls, notes, _ = core.round("0:4:1:100:0:0,1:0:0:30:0:1,0:4:3:50:0:0", wait=2000)
    (time, _, _, _), (_, _, back, width, callback, _) = notes[0], calls[1]
    assert callback == 1 and 30 <= calls[1][0] - time <= 34
    assert calls[2][4] == 0 and 50 <= calls[2][0] - (back + width) <= 53      # the main program goes on after it


def test_a_callback_during_a_call_makes_the_next_call_inside_it(lib):
    core = Core(lib)
    core.event(150, "done")
    calls, _, _ = core.round("0:200:1:100:0:0,1:0:0:10:0:1")
    assert calls[1][4] == 1 and calls[0][0] < calls[1][0] and calls[1][2] < calls[0][2]
    assert [level for level, _ in core.log("edge")] == [1, 0, 1, 0]


def test_without_a_callback_the_main_program_makes_the_call_after_the_wait(lib):
    core = Core(lib)
    calls, notes, _ = core.round("0:4:1:100:0:0,1:0:0:30:0:1", wait=500)
    assert notes == [] and calls[1][4] == 0 and 500 <= calls[1][0] - (calls[0][2] + calls[0][3]) <= 504


def test_notifications_beyond_the_table_are_counted(lib):
    core = Core(lib)
    for n in range(1030):
        core.event(100 + n, "again")
    _, notes, lost = core.round("0:4:1:20:0:0", wait=5000)
    assert (len(notes), lost) == (1024, 6)


def test_a_notification_after_the_round_is_not_stored(lib):
    core = Core(lib)
    core.event(100000, "late")
    assert core.round("0:4:1:20:0:0", wait=100)[1] == []


def test_a_call_that_the_adapter_has_not_made(lib):
    core = Core(lib)
    lib.shim_result(0, NOT_MADE)
    lib.shim_result(1, -22)
    assert [call[5] for call in core.round("0:4:1:20:0:0,1:0:0:20:0:0")[0]] == [None, -22]


@pytest.mark.parametrize("steps", ["", "0:4:1:20:0", "2:4:1:20:0:0", "0:257:1:20:0:0", "0:4:256:20:0:0", "0:4:1:20:21:0",
                                   "0:4:1:20:0:2", "0:4:1:20:0:1", "0:4:1:20:0:0,", "0:4:1:20:0:0;0:4:1:20:0:0",
                                   ",".join(["0:1:1:20:0:0"] * 10)])
def test_a_round_that_is_no_list_of_calls_is_refused(lib, steps):
    assert Core(lib).run("SPEED 1000", f"RUN 7 50 {steps}") == ["S 1000", f"ERR {'7 RANGE' if steps else '0 UNKNOWN'}"]


def test_the_speed_is_set_in_a_step_of_its_own_when_it_changes(lib):
    assert Core(lib).run("RUN 1 0 0:1:1:20:0:0") == ["ERR 1 STATE"]            # no speed is set
    core = Core(lib)
    assert core.run("SPEED 7001", "SPEED 7001", "RUN 2 0 0:1:1:20:0:0", "SPEED 7002")[:2] == ["S 7001", "S 7001"]
    assert core.log("speed") == [[7001], [7002]]
    assert Core(lib).run("SPEED 0", "SPEED") == ["ERR 0 RANGE", "ERR 0 UNKNOWN"]
    assert Core(lib, speed=-1).run("SPEED 3000", "RUN 4 0 0:1:1:20:0:0") == ["ERR 0 STATE", "ERR 4 STATE"]
    assert Core(lib, init=-1).run("SPEED 2000") == ["ERR 0 STATE"]
