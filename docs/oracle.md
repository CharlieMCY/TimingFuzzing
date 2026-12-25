# Oracle

The oracle judges the record of a round ([record.md](record.md)) with the contract of its driver ([contract.md](contract.md)). It is [host/oracle.py](../host/oracle.py), the same for every driver.

```bash
python -m host.oracle <record.json> <contract.json>
```

| Result | Meaning |
|---|---|
| `conforms` | No promise is broken |
| The broken promises, one in a line | Below |
| `no reply` | `calls` of the record is `null` |
| No verdict | `lost` of the record is not 0 |

```text
read the record with the contract:
    request  = a call of type start whose return is ok
    its data = the data units that belong to it
    its ends = what told its end
    in work  = the requests whose data has not ended

1. line   the data of each request is all on the line, and there is no other data
2. said   what each return value and each notification means holds for the requests in work at that time
3. end    each request has exactly one end
```

## The record, read with the contract

| Fact | From |
|---|---|
| A request | A call of type `start` whose `return` is the `ok` of the contract |
| An accepted stop | A call of type `stop` whose `return` is the `ok` of the contract |
| The meaning of a notification | The field of `notifications` in the contract that lists its `name`. A notification that no field lists says nothing |
| An end of a request | A notification of `whole`, `cut` or `taken` with its `request`; one whose `request` is `null` belongs to the oldest request without an end. The return of an accepted stop whose `reports` is `"return"` is an end of every request without one |
| The stop of a request | The first accepted stop that begins after the call of the request has returned and before an end of the request |
| The request of a data unit with data | The start, made before the unit, whose next `data` is the `data` of the unit |
| The request of a data unit without data | The oldest request that still lacks a data unit, and that no stop has ended before the unit |
| The transfer of a request | From its call to the end of its last data unit. Without `line` in the record: to its first end |
| A request in work | From its call to the end of its transfer and of its first end. A request that a stop has met, or whose notification of `taken` has come, is in work no longer |

## 1. The line

Is every data unit on the line the data of an accepted request, and is it all there?

| Broken promise | Condition |
|---|---|
| `line: data missing` | A request that no stop has met has fewer data units than its `size` |
| `line: data after the end of its request was told` | A data unit of a request begins after the first end of the request, and that end is no `taken` |
| `line: data of a refused request` | A data unit belongs to a start that was not accepted |
| `line: data of no request` | A data unit belongs to no request |

## 2. What the driver says

Is what the driver says true for the device at that time? A return value speaks of some moment of its call, and a notification of the moment at which it comes.

| The driver says | The device |
|---|---|
| A start is accepted | Fewer requests than `capacity` are in work |
| A start returns `full` | As many requests as `capacity` are in work |
| A stop is accepted | A request is in work |
| A stop returns `idle` | No request is in work |
| A query returns `busy` | A request is in work |
| A query returns `idle` | No request is in work |
| A notification of `whole` | All data of its request is on the line |
| A notification of `cut` | A stop has met its request |
| A notification of `flushed` | All data of all requests so far is on the line |
| A notification of `whole` or `cut` with an `amount` | So many data units of its request are on the line |

| Broken promise | Condition |
|---|---|
| `said: start accepted, had to be refused`, `said: start refused, had to be accepted` | The statement holds at no moment of the call |
| `said: stop accepted, had to be refused`, `said: stop refused, had to be accepted` | The same for a stop |
| `said: busy, but no request is in work`, `said: idle, but a request is in work` | The same for a query |
| `said: start refused with another code`, `said: stop refused with another code` | The return value is neither `ok` nor the `full` or `idle` of the contract |
| `said: complete, before all data was transferred` | `whole` comes before the last data unit of its request has ended, or the request lacks data |
| `said: ended early, but nothing stopped it` | `cut` comes for a request that no accepted stop has met |
| `said: flushed, before all data was transferred` | `flushed` comes while data of an earlier request is not on the line |
| `said: wrong amount` | The `amount` is not the number of data units of the request on the line |

## 3. The end

Does the driver tell the end of every accepted request exactly once?

| Broken promise | Condition |
|---|---|
| `end: never reported` | A request has no end |
| `end: reported more than once` | A request has two ends |
| `end: reported without an open request` | A notification of `whole`, `cut` or `taken` is the end of no request, and tells the end of no stop |
| `end: reported for a refused request` | A notification names a start that was not accepted |
| `end: stop accepted, never reported` | An accepted stop whose `reports` is `"stop"` has no notification of `cut` after its begin |
| `end: flushed never reported` | No notification of `flushed` follows a request that no stop has met |
| `end: flushed reported with nothing sent` | A notification of `flushed` comes with no request since the one before |

## Where there is no verdict

| Case | Verdict |
|---|---|
| A statement holds at some moment of the call, with the `margin` of the data units | Not broken |
| A value of the contract is `null` | No promise that needs it is judged |
| `full` or `idle` of a call is its `ok` | The return value of the call is not judged |
| `reports` of a stop is `null` | The round is judged with each of its three values, and one that conforms is enough |
| A call lies inside another call | The round is judged with each order in which the two can have taken effect, and one that conforms is enough |
| `return` of a call is `null` | The call says nothing |
| `line` of the record is `null` | Question 1 is not asked |
