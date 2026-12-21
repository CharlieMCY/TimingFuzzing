"""Tests of the observer's edge times and their text form
(firmware/observer/trace.c), built for the host with gcc and loaded with ctypes."""

import ctypes
import os
import random
import subprocess

import pytest

from host.wire import numbers

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(REPO, "firmware", "observer", "trace.c")
HALF = 0x8000


class Trace(ctypes.Structure):
    _fields_ = [("value", ctypes.POINTER(ctypes.c_uint16)), ("seen", ctypes.POINTER(ctypes.c_uint16)),
                ("edges", ctypes.c_uint32), ("notes", ctypes.c_uint32)]


class Walk(ctypes.Structure):
    _fields_ = [("rise", ctypes.POINTER(Trace)), ("fall", ctypes.POINTER(Trace)), ("r", ctypes.c_uint32),
                ("f", ctypes.c_uint32), ("note_r", ctypes.c_uint32), ("note_f", ctypes.c_uint32),
                ("level", ctypes.c_uint)]


@pytest.fixture(scope="module")
def lib(tmp_path_factory):
    path = tmp_path_factory.mktemp("trace") / "libtrace.so"
    subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-fPIC", "-shared",
                    "-fsanitize=undefined", "-fno-sanitize-recover=all", SOURCE, "-o", str(path)], check=True)
    lib = ctypes.CDLL(str(path))
    lib.trace_time.restype = ctypes.c_uint32
    lib.trace_time.argtypes = [ctypes.POINTER(Trace), ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32)]
    lib.trace_text.argtypes = [ctypes.c_uint32, ctypes.c_char_p]
    lib.trace_walk_start.argtypes = [ctypes.POINTER(Walk), ctypes.POINTER(Trace), ctypes.POINTER(Trace), ctypes.c_uint]
    lib.trace_walk_next.argtypes = [ctypes.POINTER(Walk), ctypes.POINTER(ctypes.c_uint32)]
    return lib


def captured(times, late, end=0):
    """What the firmware holds for edges at `times`: the 16-bit counter values,
    and the number of edges at each half period, noted `late(k)` ticks after it.
    `end`: a time that the capture reaches at least."""
    notes = max([end, *times]) // HALF + 2
    seen = [sum(t < (k + 1) * HALF + late(k) for t in times) for k in range(notes)]
    return Trace((ctypes.c_uint16 * len(times))(*(t & 0xFFFF for t in times)),
                 (ctypes.c_uint16 * notes)(*seen), len(times), notes)


def times_of(lib, trace, first=0):
    note = ctypes.c_uint32(0)
    return [lib.trace_time(ctypes.byref(trace), edge, ctypes.byref(note)) for edge in range(first, trace.edges)]


@pytest.mark.parametrize("seed", range(20))
def test_times_survive_the_wrap_of_the_counter(lib, seed):
    rng = random.Random(seed)
    times, now = [], 0
    for _ in range(400):
        now += rng.choice([1, 17, 140, 1250, 30000, 70000, 400000])   # also gaps of many periods
        times.append(now)
    trace = captured(times, lambda k: rng.randrange(HALF // 2))        # a note up to a quarter period late
    assert times_of(lib, trace) == times
    assert times_of(lib, trace, 123) == times[123:]                    # a walk can start at any edge


def test_edges_next_to_a_note(lib):
    times = [HALF - 1, HALF, HALF + 1, 2 * HALF - 1, 2 * HALF, 5 * HALF, 5 * HALF + 40]
    for late in (0, 1, 40, HALF // 2 - 1):
        assert times_of(lib, captured(times, lambda k: late)) == times


def walked(lib, rise, fall, level):
    walk, time, times = Walk(), ctypes.c_uint32(0), []
    lib.trace_walk_start(ctypes.byref(walk), ctypes.byref(rise), ctypes.byref(fall) if fall is not None else None, level)
    while lib.trace_walk_next(ctypes.byref(walk), ctypes.byref(time)):
        times.append(time.value)
    return times


def test_a_walk_over_one_trace_gives_every_edge(lib):
    times = [5, 6, HALF - 1, 3 * HALF + 7, 3 * HALF + 7, 9 * HALF]
    assert walked(lib, captured(times, lambda k: 3), None, 1) == times
    assert walked(lib, captured([], lambda k: 0), None, 0) == []


@pytest.mark.parametrize("seed", range(20))
def test_a_walk_puts_rising_and_falling_edges_in_order(lib, seed):
    """A line with pulses down to no tick at all, captured with its rising and
    its falling edges apart."""
    rng = random.Random(seed)
    level = first = rng.randrange(2)
    times, now, edges = {0: [], 1: []}, 0, []
    for _ in range(300):
        now += rng.choice([0, 0, 1, 2, 9, 300, 40000, 200000])
        level ^= 1
        times[level].append(now)                # the level after the edge: 1 for a rising one
        edges.append(now)
    late = lambda k: rng.randrange(HALF // 2)
    rise, fall = captured(times[1], late, now), captured(times[0], late, now)
    assert walked(lib, rise, fall, first) == edges


def test_a_walk_leaves_out_an_edge_that_does_not_change_the_level(lib):
    rises, falls = [100, 200, 300, 900], [150, 400, 500, 900]
    rise, fall = captured(rises, lambda k: 0, 900), captured(falls, lambda k: 0, 900)
    # low at first: up 100, down 150, up 200, (up 300: high already), down 400, (down 500: low already),
    # then both in one tick: the rising one changes the level and is first.
    assert walked(lib, rise, fall, 0) == [100, 150, 200, 400, 900, 900]
    # high at first: the rising edge at 100 changes nothing.
    assert walked(lib, rise, fall, 1) == [150, 200, 400, 900, 900]
    # A pulse to low within one tick: the falling edge changes the level and is first.
    assert walked(lib, captured([100, 900], lambda k: 0, 900), captured([900], lambda k: 0, 900), 0) == [100, 900, 900]
    assert walked(lib, rise, captured([], lambda k: 0, 900), 0) == [100]
    assert walked(lib, captured([], lambda k: 0, 900), fall, 0) == []


@pytest.mark.parametrize("value", [0, 1, 31, 32, 1023, 1024, 65535, 2**31, 2**32 - 1])
def test_text_of_a_number(lib, value):
    text = ctypes.create_string_buffer(8)
    length = lib.trace_text(value, text)
    assert 1 <= length <= 7 and numbers(text.raw[:length].decode()) == [value]


def test_numbers_of_a_line():
    assert numbers("-") == [] and numbers("") == []
    assert numbers("AB") == [0, 1] and numbers("gBf") == [32, 31]
    with pytest.raises(ValueError):
        numbers("Ag")
