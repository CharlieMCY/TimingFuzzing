# Contract of a driver

The contract of a driver is the file `contracts/<driver>.json`. It says what the return values and the notifications of the driver mean, by its documentation.

```text
{
  "calls": [
    {
      "call":   string,
      "type":   "start",
      "return": {"ok": integer, "full": null | integer},
      "quotes": {"ok": string, "full": string}
    },
    {
      "call":    string,
      "type":    "stop",
      "return":  {"ok": integer, "idle": null | integer},
      "reports": null | "request" | "stop" | "return",
      "quotes":  {"ok": string, "idle": string, "reports": string}
    },
    {
      "call":   string,
      "type":   "query",
      "return": {"busy": null | integer, "idle": null | integer},
      "quotes": {"busy": string, "idle": string}
    },
    ...
  ],
  "notifications": {
    "whole":   null | [string, ...],
    "cut":     null | [string, ...],
    "taken":   null | [string, ...],
    "flushed": null | [string, ...]
  },
  "capacity": null | integer,
  "quotes": {"whole": string, "cut": string, "taken": string, "flushed": string, "capacity": string}
}
```

## Request

A request is the work that the driver does after a call has returned. It has four stages:

1. A call is accepted. The request is open.
2. Its data goes onto the line in order, one data unit after the other.
3. It ends: all of its data is on the line, or a stop ends it early.
4. The driver tells the caller.

## Calls

| Field | Content | Stage |
|---|---|---|
| `calls` | One entry for each call of the driver, in the order of `calls` in [contracts/drivers.json](../contracts/drivers.json) | |
| `call` | The call, as `contracts/drivers.json` names it | |
| `type` | `"start"`: the call opens a request. `"stop"`: it ends the open requests early. `"query"`: it asks whether a request is open, and changes nothing | 1, 3 |
| `return` | The meaning of the return values of the call | |
| `reports` | Stop: how the caller learns that the requests have ended. `"request"`: one notification for each request that was open. `"stop"`: one notification for each accepted stop, also when no request was open. `"return"`: no notification, the requests have ended when the call returns | 3, 4 |

| Field of `return` | In a call of type | The return value that | Stage |
|---|---|---|---|
| `ok` | `start`, `stop` | Accepts the call | 1, 3 |
| `full` | `start` | Says that the driver can take no more requests | 1 |
| `idle` | `stop`, `query` | Says that no request is open | 3 |
| `busy` | `query` | Says that a request is open | |

| Form of `call` | The call |
|---|---|
| `f` | The function `f` |
| `f(X)` | The function `f` with the command `X` |
| `f: v` | The function `f`, whose return value is the field or flag `v` of its result |

| The call | Its return value, as one number |
|---|---|
| Returns a status code | That code |
| Returns nothing | 0 |
| Tells success by a number that is no status code, such as the bytes it has taken or the number of a mailbox | 0 for success, a failure as it is returned |
| Returns -1 and gives the reason in `errno` | The negated `errno` |
| Is named `f: v` | 1 if `v` is set, 0 if not |

## Notifications

| Field of `notifications` | The notifications that mean | Stage |
|---|---|---|
| `whole` | All data of a request was transferred | 4 |
| `cut` | A request ended early, because it was stopped or failed | 4 |
| `taken` | The driver has taken all data of a request and the caller may go on, while the data may still be on its way out of the device | 4 |
| `flushed` | The device has finished transferring everything it was given. Such a notification ends no request | 4 |

Each field is a list of names, or `null`.

| The notification | Its name |
|---|---|
| Has an identifier in the documentation: a callback function, the type of a callback, or an event | That identifier |
| Has none, such as a signal that the caller chooses | The word that the documentation uses for it |
| Is one of several things that one callback tells by a number that it passes | The identifier with the condition: `name == 0`, `name != 0`, `name < 0`, `name > 0`, or `name & 1` for a bit that is set, with the number of the documentation in place of `0` or `1` |

## Other fields

| Field | Content | Stage |
|---|---|---|
| `capacity` | Number of requests that can be open at the same time | 1 |
| `quotes` | For each value that is not `null`, the text of the documentation that states it, copied exactly; for a value that is `null`, no entry or an empty text. Two passages are joined with ` ... `. A call has the `quotes` of its own fields; the `quotes` of the contract are those of `whole`, `cut`, `taken`, `flushed` and `capacity` | |

A value is `null` if no sentence of the documentation states it. `ok` of a start and of a stop is never `null`.
