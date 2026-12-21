"""A simulated bench: a driver with the contract of zephyr-uart-tx, its output
line, and the observer that captures the line and the marker. It answers like
the two boards, so the campaign, the report, the audit and the sweep run on it
without hardware."""

import math
import random

from host.method import IN_CALLBACK
from host.rounds import value_of
from host.wire import DIGITS

CPU, HZ = 80_000_000, 16_000_000
LENGTH = 100
"""Cycles that a call takes."""
SPACE = 25
"""Cycles from a return to the next call when the gap is 0, as on the bench."""


def text_of(ticks):
    """The edge times as the observer sends them."""
    text, last = "", 0
    for tick in ticks:
        assert tick >= last, "the edges are in the order of time"
        value, last = tick - last, tick
        while True:
            part, value = value & 31, value >> 5
            text += DIGITS[part | (32 if value else 0)]
            if not value:
                break
    return text


class Bench:
    """Calls: 0 uart_tx, 1 uart_tx_abort. Notifications: D done, X aborted.

    free   when the driver takes the next request: "report" after its
           notification, "line" when the line is done, "data" when the last unit
           has been handed to the line, two units before the line is done, or a
           number of cycles before the line is done. The last two are faults.
    lose   with a fault, the request that is still on the line gets no notification
    told   what the notification D waits for: "line" or "data"
    lag    cycles from that moment to the notification, if no interrupt is masked
    late   cycles from the accepting call to the first unit on the line
    stuck  the driver never finishes a request: no notification, no further request
    short  units that X names less than it has sent
    skew   error of the observer's clock rate
    wander how far the ratio of the two clocks moves around that rate, as on the
           bench: slowly, and differently in every round
    lead   cycles from a marker edge at an entry to the time the target notes
    fall   cycles from the time the target notes at a return to the marker edge
    dead   numbers of the rounds without a reply
    watch  whether the observer is there
    """

    def __init__(self, free="report", told="line", lag=160, late=40, lose=False, stuck=False, short=0, skew=0.004,
                 jitter=0, dead=(), watch=True, wander=6e-4, lead=2, fall=3):
        self.free, self.told, self.lag, self.late, self.lose, self.stuck = free, told, lag, late, lose, stuck
        self.short, self.skew, self.jitter, self.dead, self.watch = short, skew, jitter, dead, watch
        self.wander, self.lead, self.fall = wander, lead, fall
        self.rng, self.clock = random.Random(0), random.Random(1)
        self.rounds, self.restarts, self.observed = [], 0, 0

    def restart(self):
        self.restarts += 1

    def run(self, speed, settle, steps, observe=True):
        self.rounds.append((speed, settle, steps))
        self.observed += observe
        if len(self.rounds) in self.dead:
            return None, None
        self.bit, self.steps = CPU / speed, steps
        self.now = self.last = self.line_free = 0
        self.requests, self.coming, self.notes, self.calls = [], [], [], {}
        self.waiting, self.masked, self.in_callback = None, False, False
        for i, step in enumerate(steps):
            if step[3] == IN_CALLBACK:
                while i not in self.calls and self.coming:
                    self.wait(min(note[0] for note in self.coming))
                if i in self.calls:
                    continue
                self.wait(self.last + settle * CPU // 1_000_000)
                self.waiting = None
            self.make(i, self.last, False)
        self.wait(self.now + settle * CPU // 1_000_000)
        fields = [len(self.rounds), len(steps), *(round(v) for i in range(len(steps)) for v in self.calls[i]), 0, len(self.notes)]
        for note in self.notes:
            fields += note
        reply = "R " + " ".join(map(str, fields))
        return reply, self.capture() if self.watch and observe else None

    # ---- the processor ----

    def wait(self, until):
        """Time passes to `until`. Notifications that are due come, unless interrupts are masked."""
        while not self.masked and not self.in_callback and any(note[0] <= until for note in self.coming):
            note = min(self.coming, key=lambda note: note[0])
            self.coming.remove(note)
            self.now = max(self.now, note[0])
            self.in_callback = True
            self.deliver(*note[1:])
            self.in_callback = False
        self.now = max(self.now, until)

    def work(self, cycles):
        """The processor works for `cycles` of its own; the callbacks that interrupt it take their time on top."""
        while not self.masked and not self.in_callback and any(note[0] <= self.now + cycles for note in self.coming):
            begin = max(self.now, min(note[0] for note in self.coming))
            cycles -= begin - self.now
            self.wait(begin)
        self.now += cycles

    def make(self, i, since, called_back):
        kind, size, gap, masked = self.steps[i]
        before = self.masked
        if masked > 0 and not called_back:
            self.wait(since + gap - masked)
            self.masked = True
        self.wait(since + gap)
        self.now += SPACE
        t_in = self.now
        following = i + 1 if i + 1 < len(self.steps) and self.steps[i + 1][3] == IN_CALLBACK else None
        self.waiting = following if size else None
        rc = self.start(i, size) if kind == 0 else self.stop()
        self.work(t_in + LENGTH - self.now if self.now < t_in + LENGTH else 0)
        self.calls[i] = (t_in, self.now, rc, int(called_back))
        if not size:
            self.waiting = following
        self.last, self.masked = self.now, before

    def deliver(self, kind, request, amount):
        """The driver calls its callback, in which the next call can be made."""
        self.notes.append((kind, request["i"], amount, round(self.now)))
        request["told"] = True
        i, self.waiting = self.waiting, None
        if i is not None:
            self.make(i, self.now, True)

    # ---- the driver ----

    def busy(self):
        return [r for r in self.requests if not r["stopped"] and (not r["told"] if r["idle"] is None else r["idle"] > self.now)]

    def start(self, i, size):
        if self.busy():
            return -16
        frame = 10 * self.bit
        begin = max(self.now + self.late + self.rng.randint(0, self.jitter), self.line_free)
        ends = [begin + frame * (n + 1) for n in range(size)]
        data = max(begin, ends[-1] - 2 * frame)
        idle = {"report": None, "line": ends[-1], "data": data}[self.free] if isinstance(self.free, str) else ends[-1] - self.free
        if self.lose:
            self.coming.clear()
        request = {"i": i, "begin": begin, "ends": ends, "idle": float("inf") if self.stuck else idle,
                   "told": False, "stopped": False}
        self.requests.append(request)
        if not self.stuck:
            self.coming.append(((ends[-1] if self.told == "line" else data) + self.lag, "D", request, size))
        self.line_free = ends[-1]
        return 0

    def stop(self):
        busy = self.busy()
        if not busy:
            return -14
        for r in busy:
            r["ends"] = [end for end in r["ends"] if end - 10 * self.bit < self.now]    # a unit that began is completed
            r["stopped"] = True
        self.coming = [note for note in self.coming if note[2] not in busy]
        self.line_free = max([end for r in self.requests for end in r["ends"]] + [self.now])
        self.now += 50
        for r in busy:
            self.deliver("X", r, max(0, len(r["ends"]) - self.short))
        return 0

    # ---- the observer ----

    def capture(self):
        """What the observer holds after the round."""
        # Three slow waves; each moves the rate by a third of `wander` at most.
        waves = [(period, self.clock.uniform(0, 2 * math.pi)) for period in (160_000, 1_600_000, 16_000_000)]

        def tick(cycle):
            moved = sum(self.wander / 3 * period / (2 * math.pi) * math.sin(2 * math.pi * cycle / period + phase)
                        for period, phase in waves)
            return int(3000.7 + (cycle + moved) / (CPU / HZ * (1 + self.skew)))

        level, output = 1, []
        for r in sorted(self.requests, key=lambda r: r["begin"]):
            for n in range(len(r["ends"])):
                value = value_of(r["i"], n)
                for place, wanted in enumerate([0, *((value >> b) & 1 for b in range(8)), 1]):
                    if wanted != level:
                        level = wanted
                        output.append(tick(r["begin"] + (10 * n + place) * self.bit))
        marker = sorted([tick(call[0] - self.lead) for call in self.calls.values()]
                        + [tick(call[1] + self.fall) for call in self.calls.values()])
        return {"hz": HZ, "channels": [[0, 1, 1, text_of(output)], [0, 0, 0, text_of(marker)], None, None]}
