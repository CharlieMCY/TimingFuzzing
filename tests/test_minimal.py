"""Tests of the reader of the minimal program (host/minimal.py)."""

from host.minimal import HEAD, ROUND, courses


def test_courses_groups_the_finished_rounds():
    rounds = [(b"A,A|T", 5, 0, 0, 0), (b"AT,A|T", 6, 0, 0, 0), (b"A,A|T", 5, 0, 0, 0), (b"|", 1, 0, 1, 2),
              (b"", 0, 0, 0, 0)]
    data = HEAD.pack(3000, 4) + b"".join(ROUND.pack(*r) for r in rounds)
    assert courses(data) == {("A,A|T", "HAL_OK", "HAL_OK", "HAL_OK"): [3000, 3002],
                             ("AT,A|T", "HAL_OK", "HAL_OK", "HAL_OK"): [3001],
                             ("|", "HAL_OK", "HAL_ERROR", "HAL_BUSY"): [3003]}
