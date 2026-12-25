# Test case and record of a round

A round is one run of a test case on the two boards. The test case says what the bench asks of the driver, and the record says what the boards observed. Both have one form for all drivers. The contract says what the values of the record mean, and the oracle judges the round from these three ([method.md](method.md)).

## Test case

| Part | Content |
|---|---|
| Clock rate | The clock rate of the peripheral in Hz |
| Calls | For each call: which call of the driver, the size of its request, the gap to the call before, and its place |
| Size | The number of data units of a request, 0 for a call that starts none. A data unit is the piece of a request that the line shows as one: a byte on a UART or an SPI bus, a data byte of a CAN frame, a fixed length of time of a timer |
| Place | The main program, the main program with interrupts masked, or a callback of the driver |
| Data | The values in the buffer of each request. No value comes twice in a buffer, and each request has its own step from one value to the next ([protocol.md](protocol.md#one-round)) |
| Length of a data unit | The clocks that a data unit takes on the line, and the clocks of a request before its first one |

The calls of a driver that are tested are listed in `calls` of [contracts/drivers.json](../contracts/drivers.json). A call is named in one of three forms:

| Form | The call |
|---|---|
| `f` | The function `f` |
| `f(X)` | The function `f` with the command `X` |
| `f: v` | The function `f`, of whose result the record takes the field or flag `v` |

The clock rates, the largest size and the length of a data unit of each driver are in [configs/bench.json](../configs/bench.json).

## Record

The record holds what the boards observed, and nothing that is computed from it. `calls` and `notifications` come from the target board, `units` from the observer board. This is the record of a round with `zephyr-uart-tx`: three bytes are sent, and a stop follows.

```json
{
  "calls": [
    {"call": "uart_tx", "entry": 25, "return": 125, "callback": false, "value": 0},
    {"call": "uart_tx_abort", "entry": 300150, "return": 300260, "callback": false, "value": -14}
  ],
  "notifications": [
    {"name": "UART_TX_DONE", "request": 0, "amount": 3, "time": 21058}
  ],
  "lost": 0,
  "units": [
    {"begin": 165, "end": 7109, "margin": 21, "value": 0},
    {"begin": 7109, "end": 14054, "margin": 21, "value": 241},
    {"begin": 14054, "end": 20998, "margin": 21, "value": 226}
  ]
}
```

| Field | Content |
|---|---|
| `calls` | One entry for each call of the test case, in its order |
| `call` | The call, as `contracts/drivers.json` names it |
| `entry`, `return` | Time just before the call and just after its return |
| `callback` | `true`: the call was made in a callback of the driver |
| `value` | The return value of the call as one number, by the first table below. `null`: the adapter did not make the call |
| `notifications` | One entry each time the driver tells the caller something that can end a request, by a callback, an event or a signal |
| `name` | The name of the notification, by the second table below |
| `request` | The call whose buffer the notification names, as the number of its entry in `calls`, counted from 0. `null`: it names none |
| `amount` | The number of data units that the notification reports. `null`: it reports none |
| `time` | When the notification came |
| `lost` | The number of notifications that are not in the record: it holds at most 64 of a round |
| `units` | One entry for each data unit that the observer board sees on the output of the driver. `null`: the round has no capture that can be read |
| `begin`, `end` | When the unit was on the line. `end` is `null` for a unit that never ended |
| `margin` | By how much the two times can be off |
| `value` | The data that the unit shows. `null`: the output carries no data, or the unit is damaged |

Every time is in CPU cycles of the target board since the start of the round. The observer board has a clock of its own; its times are set to those of the target by the marker line, which changes its level at the entry and at the return of each call.

`value` of a call is one number for every driver:

| The call | `value` |
|---|---|
| Returns a status code | That code |
| Returns nothing | 0 |
| Tells success by a number that is no status code, such as the bytes it has taken or the number of a mailbox | 0 for success, a failure as it is returned |
| Returns -1 and gives the reason in `errno` | The negated `errno` |
| Is named `f: v` | 1 if `v` is set, 0 if not |

`name` is what the documentation calls the notification:

| The notification | `name` |
|---|---|
| Has an identifier: a callback function, the type of a callback, or an event | That identifier |
| Has none, such as a signal that the caller chooses | The word that the documentation uses for it, for example `signal` |
| Is one of several things that one callback tells by a number that it passes | The identifier with the condition: `name == 0`, `name != 0`, `name < 0`, `name > 0`, or `name & 1` for a bit that is set, with the number of the documentation in place of `0` or `1` |

A notification to which the contract gives a meaning has in the record the name that the contract gives it.

## Who writes the record

| Part | Writes | From | One for each driver |
|---|---|---|---|
| Adapter | `calls` and `notifications` | The calls and callbacks of one driver | Yes |
| Decoder | `units` | The captured lines of one kind of output ([observer.md](observer.md#from-the-capture-to-data-units)) | No, one for each kind of output |
