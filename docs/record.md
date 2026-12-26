# Record of a round

The record of one run of a test case on the two boards. It has one form for all drivers. Every time is in CPU cycles of the target board, counted from the start of the round.

```text
{
  "speed": integer,
  "frame": number,
  "unit":  number,
  "calls": null | [
    {
      "call":     string,
      "size":     integer,
      "data":     null | integer,
      "place":    "main" | "masked" | "callback",
      "gap":      integer,
      "masked":   integer,
      "begin":    number,
      "end":      number,
      "callback": true | false,
      "return":   null | integer
    },
    ...
  ],
  "notifications": null | [
    {
      "name":    string,
      "time":    integer,
      "request": null | integer,
      "amount":  null | integer
    },
    ...
  ],
  "lost": null | integer,
  "wire": null | [
    {
      "begin":  number,
      "end":    null | number,
      "margin": number,
      "data":   null | integer
    },
    ...
  ]
}
```

## The round

| Field | Content |
|---|---|
| `speed` | Clock rate of the peripheral in Hz |
| `frame` | Time that a request takes on the line besides its data units |
| `unit` | Time that one data unit takes on the line. A data unit is a byte on a UART or an SPI bus, a data byte of a CAN frame, a time in which the line of a timer is high |

## Calls

| Field | Content |
|---|---|
| `calls` | One entry for each call of the test case, in its order. `null`: the target board did not answer |
| `call` | The call, as the contract of the driver names it ([contract.md](contract.md#calls)) |
| `size` | Number of data units of the request that the call asks for, 0 for a call that asks for none |
| `data` | The value that the call hands to the driver in each of its data units, another one for each call of the round. `null`: it hands over none |
| `place` | Where the test case asks for the call: `"main"`, the main program; `"masked"`, the main program with interrupts masked; `"callback"`, a callback of the driver |
| `gap` | Time that the test case asks for before the call: from the return of the call before, or, in a callback, from the notification that this callback passes on |
| `masked` | Time with interrupts masked before the call, 0 if they are not masked |
| `begin`, `end` | Time just before the call and just after its return |
| `callback` | `true`: the call was made in a callback of the driver |
| `return` | Return value of the call as one number, as the contract writes return values. `null`: the call was not made |

## Notifications

| Field | Content |
|---|---|
| `notifications` | One entry each time the driver tells the caller something that can end a request, by a callback, an event or a signal. `null`: the target board did not answer |
| `name` | Name of the notification, as the contract of the driver names it ([contract.md](contract.md#notifications)) |
| `time` | When the notification came |
| `request` | The call whose request the notification names, as the number of its entry in `calls`, counted from 0. `null`: it names none |
| `amount` | Number of data units that the notification reports. `null`: it reports none |
| `lost` | Number of notifications of the round that are not in `notifications`. `null`: the target board did not answer |

## The wire

| Field | Content |
|---|---|
| `wire` | What the observer board sees on the output of the driver: one entry for each data unit on the line. `null`: the round has no capture that can be read |
| `begin`, `end` | When the unit was on the line. `end` is `null` for a unit that never ended |
| `margin` | By how much the two times can be off ([alignment.md](alignment.md)) |
| `data` | The value that is on the line in this unit. `null`: the output carries no data. -1: the unit is damaged |
