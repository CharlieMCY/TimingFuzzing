# Oracle

The oracle judges the record of a round ([record.md](record.md)) with the contract of its driver ([contract.md](contract.md)). It is [host/oracle.py](../host/oracle.py), the same for every driver.

```bash
python -m host.oracle <record.json> <contract.json>
```

It prints the broken promises of the round, one in a line, or `conforms`.

## Reading the record

| Term | By the fields of the record and of the contract |
|---|---|
| Request | A call in `calls` whose `type` is start and whose `return` is `return.ok` |
| Accepted stop | A call in `calls` whose `type` is stop and whose `return` is `return.ok` |
| End of a request | An entry of `notifications` whose `name` is in `whole`, `cut` or `taken`: of the request that its `request` names, or, if `request` is `null`, of the request without an end. If several requests are without an end then, it is not known which of them this entry and the later entries without a request end: each is counted in 3 as an end of the oldest of them that has none, and no other check uses it. With `reports` return, the return of an accepted stop is an end of every request without one before it. |
| Data of a start on the line | The first `size` entries of `wire` whose `data` is the `data` of the start, or `null`, and whose `begin` is not before the `begin` of the start |
| Met by a stop | There is an accepted stop s with `r.end <= s.begin`, and `s.begin` not after the `time` of the first end of r |

For a call c and a request r before it (`r.end <= c.begin`), with w the last data of r on the line, e the first end of r and s the stop that met r:

| Condition | Meaning | Check |
|---|---|---|
| A | r is in work during all of c | `c.end < w.end - w.margin`, and not `s.begin < c.end`, and no end in `taken` with `time < c.end` |
| B | r can be in work at some moment of c | Not both: `e.time < c.begin`, and one of `w.end + w.margin < c.begin`, `s.begin < c.begin`, an end in `taken` with `time < c.begin` |

A check is left out if a field that it uses is `null`.

## 1. line

| Requirement | Check | Broken promise |
|---|---|---|
| Every data on the line is the data of a request | No entry of `wire` is the data of no start, and none is the data of a start that is no request | `line: data of no request`, `line: data of a refused request` |
| The data of every request is all there; a request that a stop has met can have less | The number of data of r on the line is `r.size`, or r is met by a stop | `line: data missing` |
| No data of a request begins after the driver said that it is complete or ended early | `name` of e in `whole` or `cut`: for each data w of r on the line, `w.begin - w.margin <= e.time` | `line: data after the end of its request was told` |

## 2. said

For each call c:

| Requirement | Check | Broken promise |
|---|---|---|
| A start is accepted while, at some moment, fewer requests than fit are in work | `c.return == ok`: fewer than `capacity` requests meet A | `said: start accepted, had to be refused` |
| A start is refused while, at some moment, as many requests as fit are in work | `c.return != ok`: at least `capacity` requests meet B | `said: start refused, had to be accepted` |
| A stop is accepted while, at some moment, a request is in work | `c.return == ok`: a request meets B | `said: stop accepted, had to be refused` |
| A stop is refused while, at some moment, no request is in work | `c.return != ok`: no request meets A | `said: stop refused, had to be accepted` |
| A refusal has the return value of the contract | `c.return` is `ok` or `full` for a start, `ok` or `idle` for a stop | `said: start refused with another code`, `said: stop refused with another code` |
| A query answers busy while, at some moment, a request is in work | `c.return == busy`: a request meets B | `said: busy, but no request is in work` |
| A query answers idle while, at some moment, no request is in work | `c.return == idle`: no request meets A | `said: idle, but a request is in work` |

For the first end e of each request r, and for each notification n whose `name` is in `flushed`:

| Requirement | Check | Broken promise |
|---|---|---|
| When the driver says complete, all data is on the line | `name` of e in `whole`: the number of data of r on the line is `r.size`, and `w.end - w.margin <= e.time` | `said: complete, before all data was transferred` |
| When the driver says ended early, a stop has met the request | `name` of e in `cut`: r is met by a stop | `said: ended early, but nothing stopped it` |
| The amount that the driver tells is the amount on the line | `e.amount` not `null`: `e.amount == r.size` for `whole`, `e.amount ==` the number of data of r on the line for `cut` | `said: wrong amount` |
| When the driver says flushed, all data so far is on the line | Each r with `r.end <= n.time` that no stop has met before `n.time`: the number of its data on the line is `r.size`, and `w.end - w.margin <= n.time` | `said: flushed, before all data was transferred` |

## 3. end

| Requirement | Check | Broken promise |
|---|---|---|
| Every request has exactly one end | The number of ends of r is 1 | `end: never reported`, `end: reported more than once` |
| Every notification of an end belongs to a request | No notification with `name` in `whole`, `cut` or `taken` is the end of no request, and none names a start that is no request. With `reports` stop, a notification in `cut` can instead tell the end of an accepted stop | `end: reported without an open request`, `end: reported for a refused request` |
| A stop that tells its own end has told it | `reports == "stop"`: after each accepted stop s there is a notification with `name` in `cut` and `time >= s.begin` | `end: stop accepted, never reported` |
| After a request that no stop has met, the driver says flushed | The contract has `flushed`: no request that no stop has met has its `end` after the `time` of the last notification in `flushed` | `end: flushed never reported` |
| Before each flushed there is a new request | The contract has `flushed`: before the `time` of each notification in `flushed`, and after that of the one before it, lies the `end` of a request | `end: flushed reported with nothing sent` |

## Incomplete record

| Case | Check | Result |
|---|---|---|
| The target board has not answered | `calls` is `null` | `no reply`, and none of the three questions is asked |
| The round has more notifications than the record holds | `lost != 0` | `notifications lost`, and none of the three questions is asked |
| The record has no data of the line | `wire` is `null` | 1 is not asked; in A and B, `e.time` stands for `w.end` |
