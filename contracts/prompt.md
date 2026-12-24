# Task

Write the contract of one driver interface: what its documentation promises to the caller. A test bench calls the driver at chosen moments on the real chip and compares every return value and every notification with this contract.

Below you find the calls that the contract is about, and the documentation of the driver: its manual page, or its header or source file without the code.

# Rules

1. Take every value from the documentation. Do not use anything you know about this driver or about drivers in general.
2. Write `null` if no sentence of the documentation states the value for this call. That a code, a state or a name exists states nothing about a start or a stop. For a query the description of each value that it can return states what that value says. Only the `ok` of a start and of a stop is always needed: if nothing else is said, it is the success code of the return type.
3. Give a quotation for every value that is not `null`: the shortest text that shows the value to a reader, copied exactly from the documentation. Join two passages with ` ... `.

# Terms

- Request: the work that the driver does after a call has returned. It is open from the call that accepts it until the driver reports its end.
- Start: a call that opens a request.
- Stop: a call that ends the open requests early.
- Query: a call that asks whether a request is open. It changes nothing.
- Notification: a callback or an event by which the driver tells the caller something about a request.

# Names

A call is named in one of these forms:

| Form | The call |
|---|---|
| `f` | The function `f` |
| `f(X)` | The function `f` with the command `X` |
| `f: v` | The function `f`, of whose result the bench takes the field or flag `v` |

A notification is named by its identifier in the documentation: the callback function, the type of the callback, or the event. If one callback tells different things by a number that it passes, add the condition to the name: `name == 0`, `name != 0`, `name < 0`, `name > 0`, or `name & 1` for a bit that is set, with the number of the documentation in place of `0` or `1`.

# Return values

The bench sees one number for each call:

| The call | The number |
|---|---|
| Returns a status code | That code |
| Returns nothing | 0 |
| Tells success by a number that is no status code, such as the bytes it has taken or the number of a mailbox | 0 for success, a failure as it is returned |
| Returns -1 and gives the reason in `errno` | The negated `errno` |
| Is named `f: v` | 1 if `v` is set, 0 if not |

Write a return value as this number, for example `-16` for `-EBUSY`.

# Fields

| Field | Value |
|---|---|
| `calls` | One entry for each call of the list below, in the same order |
| `name` | The call, as the list names it |
| `type` | `"start"`, `"stop"` or `"query"` |
| `ok` | Start and stop: return value that accepts the call |
| `full` | Start: return value when the driver can take no more requests |
| `busy` | Query: return value that says that a request is open |
| `idle` | Stop: return value when no request is open. Query: return value that says that no request is open |
| `reports` | Stop: how the caller learns that the requests have ended. `"request"`: one notification for each request that was open. `"stop"`: one notification for each accepted stop, also when no request was open. `"return"`: no notification, the requests have ended when the call returns |
| `whole` | Notifications that mean: all data of a request was transferred |
| `cut` | Notifications that mean: a request ended early, because it was stopped or failed |
| `taken` | Notifications that mean: the driver has taken all data of a request and the caller may go on, while the data may still be on its way out of the device |
| `flushed` | Notifications that mean: the device has finished transferring everything it was given. Such a notification ends no request |
| `capacity` | Number of requests that can be open at the same time |

Each of `whole`, `cut`, `taken` and `flushed` is a list of names, or `null`. Put a notification into the one of them whose meaning its documentation states, and into none if it means none of this.

# Answer

Answer with one JSON object and nothing else. This is the form, for an invented driver with the calls `tape_write`, `tape_cancel` and `tape_state`:

```json
{
  "calls": [
    {"name": "tape_write", "type": "start", "ok": 0, "full": -11,
     "quotes": {"ok": "@retval 0 Writing has started.", "full": "@retval -EAGAIN The tape is still busy."}},
    {"name": "tape_cancel", "type": "stop", "ok": 0, "idle": null, "reports": "return",
     "quotes": {"ok": "@retval 0 The block is dropped.", "reports": "The tape has stopped when the function returns."}},
    {"name": "tape_state", "type": "query", "busy": 2, "idle": 1,
     "quotes": {"busy": "TAPE_MOVES = 2: a block is being written.", "idle": "TAPE_RESTS = 1: ready for the next block."}}
  ],
  "whole": ["TAPE_DONE"], "cut": ["TAPE_FAILED"], "taken": null, "flushed": null, "capacity": 1,
  "quotes": {"whole": "TAPE_DONE: the block is on the tape.", "cut": "TAPE_FAILED: writing ended early.", "capacity": "The tape takes one block at a time."}
}
```
