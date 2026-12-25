# Task

Write the contract of one driver: what its documentation promises to the caller. A test bench calls the driver at chosen moments on the real chip and compares every return value and every notification with this contract.

Below you find the calls of the driver that the contract is about, and the documentation of the driver: its manual page, or its header or source file without the code.

# Rules

1. Take every value from the documentation. Do not use anything you know about this driver or about drivers in general.
2. Write `null` if no sentence of the documentation states the value for this call. That a code, a state or a name exists states nothing about a start or a stop. For a query the description of each value that it can return states what that value says. Only the `ok` of a start and of a stop is always needed: if nothing else is said, it is the success code of the return type.
3. Give a quotation for every value that is not `null`: the shortest text that shows the value to a reader, copied exactly from the documentation. Join two passages with ` ... `.
4. Answer with one JSON object of the structure below and nothing else.

# Terms

- Request: the work that the driver does after a call has returned. A call is accepted, and the request is open. Its data goes onto the line in order, one data unit after the other. It ends when all of its data is on the line, or when a stop ends it early. The driver tells the caller.
- Start: a call that opens a request.
- Stop: a call that ends the open requests early.
- Query: a call that asks whether a request is open. It changes nothing.
- Notification: a callback, an event or a signal by which the driver tells the caller something about a request.

# Structure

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

# Calls

| Field | Content |
|---|---|
| `calls` | One entry for each call of the list below, in the same order |
| `call` | The call, as the list names it |
| `type` | `"start"`, `"stop"` or `"query"` |
| `return` | The meaning of the return values of the call, by the next table |
| `reports` | Stop: how the caller learns that the requests have ended. `"request"`: one notification for each request that was open. `"stop"`: one notification for each accepted stop, also when no request was open. `"return"`: no notification, the requests have ended when the call returns |

| Field of `return` | In a call of type | The return value that |
|---|---|---|
| `ok` | `start`, `stop` | Accepts the call |
| `full` | `start` | Says that the driver can take no more requests |
| `idle` | `stop`, `query` | Says that no request is open |
| `busy` | `query` | Says that a request is open |

A call of the list is named in one of three forms:

| Form | The call |
|---|---|
| `f` | The function `f` |
| `f(X)` | The function `f` with the command `X` |
| `f: v` | The function `f`, whose return value is the field or flag `v` of its result |

A return value is written as one number:

| The call | The number |
|---|---|
| Returns a status code | That code, for example `-16` for `-EBUSY` |
| Returns nothing | 0 |
| Tells success by a number that is no status code, such as the bytes it has taken or the number of a mailbox | 0 for success, a failure as it is returned |
| Returns -1 and gives the reason in `errno` | The negated `errno` |
| Is named `f: v` | 1 if `v` is set, 0 if not |

# Notifications

| Field of `notifications` | The notifications that mean |
|---|---|
| `whole` | All data of a request was transferred |
| `cut` | A request ended early, because it was stopped or failed |
| `taken` | The driver has taken all data of a request and the caller may go on, while the data may still be on its way out of the device |
| `flushed` | The device has finished transferring everything it was given. Such a notification ends no request |

Each field is a list of names, or `null`. A notification stands in the one field whose meaning its documentation states, and in none if it means none of this.

| The notification | Its name |
|---|---|
| Has an identifier in the documentation: a callback function, the type of a callback, or an event | That identifier |
| Has none, such as a signal that the caller chooses | The word that the documentation uses for it |
| Is one of several things that one callback tells by a number that it passes | The identifier with the condition: `name == 0`, `name != 0`, `name < 0`, `name > 0`, or `name & 1` for a bit that is set, with the number of the documentation in place of `0` or `1` |

# Other fields

| Field | Content |
|---|---|
| `capacity` | Number of requests that can be open at the same time |
| `quotes` | For each value that is not `null`, its quotation. A call has the `quotes` of its own fields; the `quotes` of the contract are those of `whole`, `cut`, `taken`, `flushed` and `capacity` |
