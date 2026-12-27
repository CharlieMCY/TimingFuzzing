"""Tests of a round and its record (host/record.py) with a played target board."""

from fakes import fake_board

from host import record
from host.protocol import seal
from host.serialport import Port
from host.wire import Unit

CASE = {"speed": 115200, "calls": [
    {"call": "tx", "size": 8, "data": 47, "place": "main", "gap": 1000, "masked": 0},
    {"call": "abort", "size": 0, "data": None, "place": "masked", "gap": 3000, "masked": 500},
    {"call": "tx", "size": 4, "data": 87, "place": "callback", "gap": 200, "masked": 0}]}
NAMES = ["tx", "abort"]
SPEED = "SPEED 115200"
RUN = "RUN 5 9000 0:8:47:1000:0:0,1:0:0:3000:500:0,0:4:87:200:0:1"
SET = (seal("S 115200") + "\n").encode()
LINES = ["R 5 3 2 0 1000 4 1090 6 0 0 4100 4 4200 4 0 - 4500 6 4560 4 1 -16",
         "N 5 4296 0 3 UART_TX_ABORTED", "N 5 9100 - - spi_callback_t == 0"]
QUIET = LINES[0].replace("R 5 3 2 0", "R 5 3 0 0")
"""The same round without notifications."""
PING = (seal("T 2 some-head 80000000") + "\n").encode()


def target_of(lines):
    def answer(request):
        if request in ("PING", SPEED):
            return PING if request == "PING" else SET
        return "".join(seal(line) + "\n" for line in lines).encode()
    return answer


def test_the_request_of_a_round():
    assert record.request(5, CASE, NAMES, 9000) == RUN


def test_the_reply_of_the_target(board):
    board_fd, path = board
    with fake_board(board_fd, target_of(LINES)) as seen:
        port = Port(path)
        target = record.Target(port, "some-head")
        reply = target.run(5, CASE, NAMES, 9000)
        port.close()
    assert seen.requests == ["PING", SPEED, RUN] and target.hz == 80000000
    assert reply.calls == [{"entry": (1000, 1004), "back": (1090, 1096), "callback": False, "value": 0},
                           {"entry": (4100, 4104), "back": (4200, 4204), "callback": False, "value": None},
                           {"entry": (4500, 4506), "back": (4560, 4564), "callback": True, "value": -16}]
    assert reply.notes == [{"name": "UART_TX_ABORTED", "time": 4296, "request": 0, "amount": 3},
                           {"name": "spi_callback_t == 0", "time": 9100, "request": None, "amount": None}]
    assert reply.lost == 0
    assert record.readings(reply) == [(1000, 1004), (1090, 1096), (4100, 4104), (4200, 4204), (4500, 4506), (4560, 4564)]


def test_a_target_that_does_not_answer(board):
    board_fd, path = board
    alive = [True]

    def answer(request):
        if request == SPEED:
            return SET if alive[0] else b""
        if request != "PING":
            alive[0] = False                    # this round ends the firmware, until it is started again
        return PING if alive[0] else b""

    with fake_board(board_fd, answer):
        port = Port(path)
        target = record.Target(port, "some-head")
        target.board.timeout = 0.2
        target.restart = lambda: alive.__setitem__(0, True)
        case = {"speed": 115200, "calls": CASE["calls"][:1]}
        assert target.run(5, case, NAMES, 0) is None and alive[0]
        port.close()
    assert record.record(case, None, None, 0, 0) == {
        "speed": 115200, "frame": 0, "unit": 0, "calls": None, "notifications": None, "lost": None, "wire": None}


def test_a_request_that_arrives_damaged_is_sent_again(board):
    board_fd, path = board
    answers = iter(["ERR 0 RX_ERROR", "S 115200", "ERR 0 RX_ERROR", "S 115200", QUIET])
    armed = []
    with fake_board(board_fd, lambda request: PING if request == "PING" else (seal(next(answers)) + "\n").encode()) as seen:
        port = Port(path)
        reply = record.Target(port, "some-head").run(5, CASE, NAMES, 9000, lambda: armed.append(len(seen.requests)))
        port.close()
    assert seen.requests == ["PING", SPEED, SPEED, RUN, SPEED, RUN] and reply.notes == [] and len(reply.calls) == 3
    assert armed == [3, 5]                      # after the speed is set, before each time the round is sent


def test_a_reply_that_is_lost_on_its_way_is_asked_for_again(board):
    board_fd, path = board
    answers = iter([b"", (seal(QUIET) + "\n").encode()])
    with fake_board(board_fd, lambda request: PING if request == "PING" else SET if request == SPEED else next(answers)) as seen:
        port = Port(path)
        target = record.Target(port, "some-head")
        target.board.timeout = 0.2
        reply = target.run(5, CASE, NAMES, 0)
        port.close()
    assert [request for request in seen.requests if request != "PING"] == [SPEED, record.request(5, CASE, NAMES, 0)] * 2
    assert len(reply.calls) == 3


def test_the_record_of_a_round():
    reply = record.Reply([{"entry": (1000, 1004), "back": (1090, 1096), "callback": False, "value": 0},
                          {"entry": (4100, 4104), "back": (4200, 4204), "callback": False, "value": None},
                          {"entry": (4500, 4506), "back": (4560, 4564), "callback": True, "value": -16}],
                         [{"name": "UART_TX_ABORTED", "time": 4296, "request": 0, "amount": 3}], 0)
    units = [Unit(1100, 8000.5, 47, 9.5), Unit(8000.5, float("inf"), None, 12)]
    made = record.record(CASE, reply, units, 0, 6944.4)
    assert made["calls"][0] == {"call": "tx", "size": 8, "data": 47, "place": "main", "gap": 1000, "masked": 0,
                                "begin": 1002, "end": 1093, "callback": False, "return": 0}
    assert made["calls"][1]["return"] is None and made["calls"][2]["callback"] is True
    assert (made["speed"], made["frame"], made["unit"], made["lost"]) == (115200, 0, 6944.4, 0)
    assert made["notifications"] == reply.notes
    assert made["wire"] == [{"begin": 1100, "end": 8000.5, "margin": 9.5, "data": 47},
                            {"begin": 8000.5, "end": None, "margin": 12, "data": None}]
