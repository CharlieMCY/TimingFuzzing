# Alignment of the two boards

The times of a record ([record.md](record.md)) are on one axis: CPU cycles of the target board, counted from the start of the round. The times in `wire` come from the observer board and are converted to this axis. The lines are decoded on the observer's own time, so what a data unit holds does not depend on the conversion; only the begin and the end of each unit are converted. `margin` is the bound of the error of this conversion.

## Two counters

| Board | Counter | One count | What it times |
|---|---|---|---|
| Target | Cycle counter of the CPU, read by the program | 12.5 ns, a cycle | The entry and the return of each call, each notification |
| Observer | A timer, whose value the hardware stores at each edge of a pin | 62.5 ns, a tick | Each edge of the marker and of the output of the driver |

## Points

The marker is a line from the target to the observer. At the entry and at the return of each call the target reads its counter, changes the level of the marker, and reads its counter again: three instructions in a row, with interrupts masked. The edge lies between the two readings `r1` and `r2`.

| Board | Time of the edge |
|---|---|
| Target | `(r1 + r2) / 2` cycles |
| Observer | The tick that it stores for the edge |

The two times of one edge are a point. A round with n calls has 2n points `(T_k, c_k)`, `T_k` in ticks and `c_k` in cycles.

## Conversion

A time of `x` ticks on the observer is `c` cycles on the target:

| `x` lies | `c` |
|---|---|
| Between two points `k` and `k+1` | `c_k + (x − T_k) / (T_{k+1} − T_k) × (c_{k+1} − c_k)` |
| Before the first point or after the last one, `e` being that point | `c_e + (x − T_e) × (c_last − c_first) / (T_last − T_first)` |

## Margin

| Source of error | Bound | From |
|---|---|---|
| The observer stores whole ticks | 1 tick | The rate of its timer |
| The target reads its counter beside the edge | `(r2 − r1) / 2` of the point; between two points the larger of the two | The two readings of each point |
| The rate of the two counters against each other changes | The distance to the nearest point, times a ratio | The calibration below |
| Before the first point and after the last one, the rate is that of the whole round | The distance to that point, times what the first and the last point leave open in the rate: one tick and their two bounds, divided by the distance between them | The points of the round |

The margin of a converted time is the sum of these bounds. A time that a decoder computes, such as the end of a UART frame, adds the bound of that computation.

Two times that are less than a margin apart have no order for the oracle.

## Check of a round

| Check | If it fails |
|---|---|
| The marker is low at the start, and has two edges for each call | `wire` of the record is `null` |
| Each point but the first and the last one, computed from its two neighbours by the conversion, lies within one tick, the bounds of the three points and the ratio times the distance to the nearer neighbour | `wire` of the record is `null` |

## Calibration

The ratio is measured before the tests with the target firmware itself and the adapter `none`, which has no driver: a call of it only takes 64 cycles for each data unit of its size. A round has nine calls: an entry 12.5 µs to 102 ms after the return before it, and a return 0.8 µs to 0.2 ms after its entry. The clock of the target is that of the tests, 80 MHz from the internal 16 MHz oscillator.

```bash
firmware/target/build.sh none head
python -m host.calibrate measure runs/calibration/<name>.jsonl --rounds 2000    # flashes the build
python -m host.calibrate report runs/calibration/<name>.jsonl
```

Each point is computed from other points and compared with its own time on the target:

| The point | Computed from | Kept of each |
|---|---|---|
| Lies between two points | The point 1, 2, 4 or 8 places before it and the one as many places after it | The difference, less the bounds without the ratio, divided by the distance to the nearer of the two |
| Lies after the last point | All points before it, as a round that ends there | The difference, less the bounds without the ratio, divided by the distance to the last point |

The ratio is the largest value that is kept.

| | Measured on 2026-12-25 |
|---|---|
| Rounds | 4000, in two measurements of 2000; all with a usable capture |
| Distance of the two readings of an edge | 4 to 6 cycles: a bound of 2 to 3 cycles, 25 to 37.5 ns |
| Cycles in one tick | 4.9963 to 5.0028 over the rounds |
| Points between two points | 168000. Up to 10000 cycles from the nearer of the two, the largest difference is 9.15 cycles. Largest value kept: 0.0592 % |
| Points after the last point | 64000. Largest value kept: 0.0625 % |
| Ratio | 0.0625 %. The two measurements alone give 0.0625 % and 0.0501 % |
| Margin at a point | One tick and the bound of the point: 7 to 8 cycles, 87.5 to 100 ns |

Converted with this ratio, each of the 4000 rounds passes the check of a round. Each of 124000 points, left out of its round and converted from the others, lies inside its margin.

## Independent check

The frames that a UART driver sends follow each other at whole bit times of the target. The begin of each frame, converted to cycles, is compared with this grid. The result is the largest difference, as a part of the margin.
