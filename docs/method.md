# Methods

A method makes the test cases of a run, one after the other, has each run on the boards, and judges its record with the oracle ([oracle.md](oracle.md)). Five methods are compared. They differ in where they take the state of the hardware from: what the driver says, a computation, or the capture of the observer board.

## Test case

A test case is the speed of the round and its calls, in the fields that the record keeps of them ([record.md](record.md)):

```text
{"speed": integer,
 "calls": [{"call": string, "size": integer, "data": null | integer,
            "place": "main" | "masked" | "callback", "gap": integer, "masked": integer}, ...]}
```

A new case draws each part at random:

| Part | Drawn from |
|---|---|
| Speed | The `speeds` of the driver's form in [configs/bench.json](../configs/bench.json) |
| Calls | 2 to 8, each any call of the contract |
| Place | The three places with the same chance. The first call is in the main program |
| Size of a start | 1 to `most` of the form, spread evenly over the orders of magnitude |
| Data of a start | A value of `data` of the form, another one for each start of the case. `null` where the form has none |
| Gap | 0 to 1.25 times the computed time of the largest request of the case. For a call in a callback, spread evenly over the orders of magnitude |
| Masked time | 1 cycle to the whole gap, spread evenly over the orders of magnitude |

Every method begins with the same 8 cases: a start that meets a request, a stop that meets a request, a start after a stopped request, all in the main program, and random cases to make eight. A driver without a stop has the first of the three.

## The round of a case

The bench adds two things to a case when it runs it:

| | |
|---|---|
| A last request | One more start after the calls of the case, which shows whether the driver still works. Its `size` is 8, or `most` of the form if that is less; its `data` is the highest value of `data` that no start of the case has. It is made in the main program, after the computed time of all requests of the case and 0.5 ms more |
| The time after the last call | The round goes on for 1.1 times the computed time of its largest request and 1 ms more. By then every request has ended, and a call that waits for a callback has got one |

## Computed time of a request

A request begins with the `begin` of its call and takes `frame + unit × size`, with `frame` and `unit` of the record: the `clocks` of the form, in cycles. A timer, whose form has no `clocks`, takes as many clocks of the speed of the round as the value of the data of the request. After an accepted stop the data unit that has begun completes, and no more follow.

## Key moments

Each request has three key moments:

| Key moment | From the record |
|---|---|
| Its data begins | `begin` of its first data on the line |
| Its data ends | `end` of its last data on the line |
| The driver tells its end | `time` of its first end |

## State of a request

At any moment a request is in one of nine cells. The row is what the device does with its data, the column what the driver has told of its end:

| Data on the line | No end told | Told: complete | Told: cut short |
|---|---|---|---|
| Not begun | S1 | S2 | S3 |
| Moving | S4 | S5 | S6 |
| Ended | S7 | S8 | S9 |

| Part of the cell | By the record and the contract |
|---|---|
| Row | Before the moment at which its data begins, between that and the moment at which its data ends, after it |
| Column | The first end of the request before the moment: none, one in `whole` or `taken`, one in `cut` |

For each call and each request before it, a round gives one state combination:

| Part | Values |
|---|---|
| The call of the request and the call | The calls of the contract |
| Place of the call | `place` of the call |
| Answer | `return` is `ok`, or not |
| Cell at the `begin` of the call, cell at its `end` | S1 to S9 |

Where it is not known which of several requests a notification ends ([oracle.md](oracle.md#reading-the-record)), these requests give no state combination with a call whose `end` is not before the `time` of that notification.

A state combination says where a call met a request. Whether the driver was right there is the oracle's part.

## Saved cases and mutation

A method with saved cases keeps the first case that shows a state combination, and the first that shows a set of broken promises. Its next case is a mutation of a saved case, chosen at random. The three mutations have the same chance:

| Mutation | Change |
|---|---|
| Time | Moves one call next to a key moment of an earlier request of the saved round: the moment falls at a random place from one length of the call before the call to one length after it. Without the placing by key moments the call moves to a random time |
| Random | Another size, another data, another gap, another place or another speed |
| Sequence | Adds, removes or replaces a call |

```text
8 first cases ──> saved cases ──> choose one ──> mutate ──> round on the boards ──> record ──> oracle
                       ^                                                                          │
                       └────────── new state combination, or new set of broken promises ──────────┘
```

A measured key moment is used where the moved call cannot have changed it. For a stop, and for a call before it, the end of the data of the request that the stop met is the computed one. Where the new case has another size, another data or another speed than the saved round, each request begins where it was measured and takes its computed time.

## The five methods

| Method | Cases | Calls placed by key moments | State of the hardware from | Questions of the oracle |
|---|---|---|---|---|
| `random` | New at random | No | What the driver says: the data of a request moves until its first end and has ended after it | 2 and 3, on the record without `wire` |
| `theoretical` | New at random, one call of each placed | The computed ones | The computed time of each request | 2 and 3, with the computed data in the place of `wire` |
| `observation` | The cases of `random` | No | `wire` of the record | 1, 2 and 3 |
| `state` | Saved cases and mutation | No | `wire` of the record | 1, 2 and 3 |
| `full` | Saved cases and mutation | The measured ones | `wire` of the record | 1, 2 and 3 |

| Pair | The two differ in |
|---|---|
| `random` and `observation` | The judging |
| `observation` and `state` | Saved cases and state coverage |
| `state` and `full` | The placing of calls by key moments |
| `theoretical` and `full` | Computed against measured, in placing and in judging; and saved cases |

Each method is its own code: it makes its own cases and judges by its own evidence, and no method uses what another one found. They share the boards, the adapter, the contract and the questions of the oracle. `random` and `theoretical` run without the observer board.

| Rule of a run | |
|---|---|
| Length | A number of test cases, the same for every method of a comparison |
| First cases | With the same seed, the same 8 cases for every method |
| Before every round | The firmware starts again |
| A round with a new set of broken promises | Is run three more times at once, on top of the test cases |

## Comparison

No method is judged by the evidence of another one. Whether a broken promise is a problem of the driver is decided for all methods by one audit, and the methods are compared by the problems that it confirms:

| Measure | Count |
|---|---|
| Problems found | Confirmed problems among the broken promises that the method reports |
| False alarms | Broken promises that the method reports and that are no problem |
| Missed problems | Confirmed problems that the method did not report |
| State coverage | State combinations that the method reached, as its own evidence tells them |
| Tests to the first problem | Cases until the first round of the method that shows a confirmed problem |
