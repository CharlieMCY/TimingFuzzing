# Method

## Problem

An asynchronous peripheral driver keeps the running state of the hardware in software. The hardware runs on its own, and the software updates its state through interrupts and callbacks. The two can differ in time, and the driver then decides on a wrong state.

The question is how the running feedback of the real hardware can guide testing to explore these time windows of inconsistent state, and how to judge automatically whether the behaviour of the driver conforms to its interface specification.

## Three things to tell apart

| | What it is | Where it comes from |
|---|---|---|
| Actual hardware state | What the peripheral does at a moment | The observer board captures the physical signal |
| Internal state of the driver | What the driver believes the peripheral does | Not available from outside |
| External behaviour of the driver | Return values of the API and callback events | The target board records them with their times |

What the driver says does not show the hardware state. In the three rounds of this example it is the same: the driver takes one request at a time, request A is accepted, and a second start B, made from 710 µs to 715 µs, is accepted too.

| A ends on the line at | Hardware state during call B | Verdict |
|---|---|---|
| 700 µs | Idle | Conforms |
| 730 µs | Still sending | Violation: B was accepted while A was in work |
| 712 µs | Changes during the call | Not enough evidence |

Only the measured end of A tells the three apart.

## Two kinds of specification

| Specification | What it says | What it becomes here |
|---|---|---|
| Reference manual of the chip, specification of the communication protocol | How to tell the hardware state from physical signals and hardware events | A decoder, chosen by the `signal` entry of the driver |
| API documentation of the driver | Which behaviour the driver must show in each operating state | The contract of the driver |

## The life of a request

Every driver is described in the same terms. A request is the work that the driver does after a call has returned:

1. A call is accepted. The request is open.
2. Its data goes onto the line in order, one data unit after the other.
3. It ends: all of its data is on the line, or a stop ends it early.
4. The driver tells the caller.

## Test case, record, contract and oracle

| | Says | Comes from | One for each driver |
|---|---|---|---|
| Test case | What the bench asks of the driver | The method | No, one form for all |
| Record | What the boards observed | The target board and the observer board | No, one form for all |
| Contract | What the values of the record mean | The documentation of the driver | Yes |
| Oracle | Whether what happened is allowed | Fixed rules on the three above | No |

A test case and a record hold no meaning, a contract holds nothing of a round, and the oracle holds no word of a driver. The forms of the test case and of the record are in [records.md](records.md), that of the contract in README Section 3.1.

Each stage of the life of a request has its facts in the record and their meaning in the contract:

| Stage | Record | Contract |
|---|---|---|
| 1. Accepted | The call, its times and its return value | Which call is a start; which return value accepts it and which says that no more request fits; how many requests fit |
| 2. Data on the line | The data units with their times and their values | Nothing |
| 3. Ended | The call, its times and its return value | Which call is a stop; which return value accepts it and which says that no request was open; how the caller learns of the end |
| 4. Told | The notification with its time, its request and its amount | Which notification means complete, cut short, taken or flushed |
| Asked in between | The call, its times and its return value | Which call is a query; which return value says busy and which idle |

## One round

A test case is a clock rate of the peripheral (for a UART the baud rate) and 2 to 8 calls. A call starts a request, stops the open ones, or asks the driver whether one is open. It has a size if it is a start, a gap to the call before, and a place: the main program, the main program with interrupts masked, or a callback of the driver. One run of a case on the boards is a round. Its record has two sides, the second only for the methods that use the observer:

| Side | Board | Content |
|---|---|---|
| What the driver said | Target | The time before each call and after its return, each return value, each notification with its time |
| What the device did | Observer | Each data unit on the output of the driver with its begin, its end and the data that it shows |

The data units come from the capture of the observer in three steps:

| Step | How |
|---|---|
| One time for both boards | The marker changes its level next to the moment at which the target notes the time of an entry or of a return; no interrupt runs between an edge and its note. These edges tie the timer of the observer to the cycle counter of the target, in every round |
| Data units | The decoder turns the edges of the output into data units with a begin and an end. For a UART a unit is one frame: start bit, 8 data bits, stop bit |
| Margin | Every time of the line has a margin: what it can be off by. Next to a marker edge, where a call meets the hardware, it is 20 CPU cycles (0.25 µs) for the end of a UART frame: two ticks of the observer's timer, the cycles between a marker edge and the note of its time, and what the decoder computes from the nominal clock rate. The two boards run from separate oscillators, so the margin grows by 0.1 % of the distance to the nearest marker edge; for an end that the decoder computes, the distance counts from the begin of its data unit |

## The course of a round

The test case, the record and the contract together give the course of the round: what happened to each request. The three parts of the method below all work on it.

| Fact of the course | From |
|---|---|
| A start or a stop is accepted | Its return value in the record is the `ok` of the contract |
| A request has ended | The first notification that names it; one that names no request ends the oldest open one. The return of an accepted stop ends the open requests if its `reports` is `return` |
| The request and the place of a data unit | Below |

A data unit on a bus shows a value. Each request of the test case has its own values in its buffer, so the value names a place in a request, and two values in a row name the request. The unit belongs to the request that waits for just this place. A unit that was on the line while an accepted stop was at work can be cut and then show any value: it belongs to a request only if that request waits for it.

A data unit on an output without data shows only its time:

| Output | A unit is | It belongs to |
|---|---|---|
| A pulse for each data unit (`halves`) | One data unit | The oldest accepted request that still lacks a unit, and that no stop has ended before |
| A level while the device works (`during`) | All the time in which the device works on a request | The last request accepted before it. It stands for as many data units as its time has room for, by the length of a data unit of the test case, counted from the entry of the call |
| A level of a counter that goes round (`laps`) | One of up to three highs of a request | The last request accepted before it. Of the highs of one request the second is all the time in which the device works on it, or the only one; the others are left out |

Each request then has three key moments:

| Key moment | From |
|---|---|
| Its data begins on the line | Data units of the record |
| Its data ends on the line | Data units of the record |
| The driver tells its end: a callback that says "complete", one that says "cut short", or the return of a stop whose return tells it | Notifications and calls of the record |

## Three parts

| Part | Question |
|---|---|
| State coverage | Where did a call meet an earlier request? |
| Boundary mutation | When does the next call come? |
| Oracle | Do both sides of the record tell one course of events that the documentation allows? |

The parts do not depend on each other. State coverage says where a test has been, not whether the driver was right there: that is the oracle's part alone.

## State coverage

At any moment a request is in one of nine cells. The row is what the device does with it, the column what the driver has told the caller about its end:

| Data on the line | No end told | Told: complete | Told: cut short |
|---|---|---|---|
| Not begun | S1 | S2 | S3 |
| Moving | S4 | S5 | S6 |
| Ended | S7 | S8 | S9 |

A call lasts from its entry to its return. For each call and each request accepted before it, a round gives one state combination:

| Part | Values |
|---|---|
| Kind of the request and kind of the call | The calls of the driver |
| Place of the call | Main program, main program with interrupts masked, callback; for a callback also the kind of the call that it interrupted, if any |
| Answer | Accepted or not |
| Cell at the entry of the call, cell at its return | S1 to S9 |

| Call | At entry | At return | Meaning |
|---|---|---|---|
| A | S4 | S4 | The whole call lies in the time in which the data moves |
| B | S4 | S7 | The data ends during the call |
| C | S4 | S8 | The data ends and the driver tells the end, both during the call |
| D | S8 | S8 | The call comes after everything |
| E | S6 | S6 | The driver has told "cut short", and the data still moves |

The first case that shows a state combination is saved. One case for each combination is enough: its round holds the key moments of all its requests. The first case that shows a set of broken promises is saved too. The cells of a call are always those of one and the same accepted request; a refused call is no request.

Not every combination can occur. S7, where the hardware is done and the driver does not know it yet, lasts as long as the interrupt waits: with interrupts masked, or while a callback runs, a call can meet it.

## Boundary mutation

The next case is a mutation of a saved case, chosen at random. Three mutations have the same chance:

| Mutation | Change |
|---|---|
| Time | Moves one call next to a key moment of an earlier request, as measured in the round of the saved case. The moment then falls at a random place from one length of the call before the call to one length after it. Without the placing by key moments (`state`) the call moves to a random time |
| Random | Another size, another gap, another place or another clock rate. A new gap is drawn from the whole range and leads away from the key moments |
| Sequence | Adds, removes or replaces a call |

```text
8 first cases ──> saved cases ──> choose one ──> mutate ──> round on the boards ──> record ──> oracle
                       ^                                                                          │
                       └────────── new state combination, or new set of broken promises ──────────┘
```

A measured key moment is used only where the moved call cannot have changed it. A stop ends a request early. For the stop itself, and for a call before it, the end of that request is therefore taken as if nothing had stopped it: the measured begin of its data and the computed time of its size.

Where a case has another size or another clock rate than the saved round, theory gives its key moments: each request begins where it was measured and takes the computed time of its data. A change of place gives the call a new random gap as well; the code shifts that call too, but from the entry that was measured with the old gap, so its time is then random. The round of the new case then gives the measured ones. These moments only choose the next case. The cells of a round always come from what was measured in that round, and a key moment that did not occur, such as the end of data that never began, is simply absent.

What a new case draws at random:

| Part | Drawn from |
|---|---|
| Calls | 2 to 8, of any kind |
| Place | One of the three places, with the same chance: main program, interrupts masked, callback. The first call is in the main program. Where the documentation forbids a call in a place, the adapter does not make it and returns `REFUSED`: the language model decides that when it writes the adapter |
| Size | 1 to 256 data units, spread evenly over the orders of magnitude; less where a request cannot be that large |
| Gap | 0 to 1.25 times the largest request of the case. In a callback spread evenly over the orders of magnitude |
| Masked time before a call | 1 cycle to the whole gap, spread evenly over the orders of magnitude |

Every method begins with the same 8 cases: a request that meets a request, a stop that meets a request, a request after a stopped one, all in the main program, and random cases to make eight. A driver without a stop call has only the first of the three. After the calls of a case each round makes one more request, long after the others, which shows whether the driver still works.

By default a run ends after one hour, or before that when 20000 cases in a row have shown no new state combination and no new set of broken promises. A method without saved cases counts nothing as new and ends after 20000 cases. In a comparison every method runs the same number of cases, without a limit of time (README Section 4).

A case in which the oracle finds a broken promise is listed apart, whether its state combination is new or not. The first round with each kind of alarm is repeated three times at once, on top of the test cases; whether an alarm comes back at the same moments is settled later, cycle by cycle (below).

## Oracle

The record of a round has two sides: what the device did, and what the driver said. The oracle asks whether both tell the same course of events, and whether the documentation allows it. If there is no such course, it reports the round.

```text
test case ──┐
record ─────┼──> course of the round ──> three questions ──> conforms, or the broken promises
contract ───┘
```

Three questions follow. The name of a broken promise begins with its question:

| Question | Name | Needs the data units |
|---|---|---|
| 1. Is every data unit on the line the data of an accepted request, and is it all there? | `line` | Yes |
| 2. Is what the driver says true for the device at that time? | `said` | Yes |
| 3. Does the driver tell the end of every accepted request exactly once? | `end` | No |

The three questions cover the life of a request and nothing beyond it: not the data that a device receives, not how exact a time is, not the settings of the device.

**Question 1. The line.** The data units of an accepted request come in order, each once, with nothing in between: all of them, or the first ones if a stop has ended the request. None of them begins after the driver has told that the request has ended; one that has begun before may run out. There is no other data.

| Broken promise | Meaning |
|---|---|
| `line: data missing` | A request that nothing stopped has not all its data on the line, or a request has a gap in its data |
| `line: data repeated` | A data unit comes a second time |
| `line: data out of order` | A data unit comes before an earlier one of its request |
| `line: data of two requests mixed` | Data of another request stands between the data of one request |
| `line: data after the end of its request was told` | The driver has told that the request has ended, and then the device begins another data unit of it |
| `line: data of a refused request` | The driver has refused the call, and its data is on the line |
| `line: data of no request` | A damaged data unit, or data that no request asked for |

**Question 2. What the driver says.** The contract gives every return value and every callback a meaning, and each meaning is a statement about the device:

| The driver | It says |
|---|---|
| Accepts a start | Fewer requests than fit (`capacity`) are in work |
| Refuses a start | As many requests as fit are in work |
| Accepts a stop | A request is in work |
| Refuses a stop | No request is in work |
| Answers a query with busy | A request is in work |
| Answers a query with idle | No request is in work |
| Reports `whole` | All data of the request is on the line |
| Reports `cut` | A stop has ended the request. If the report speaks of the request and names no amount, also: before all its data was on the line |
| Reports `flushed` | All data of all requests so far is on the line |
| Reports an amount | So many data units of the request are on the line |

The adapter passes on only callbacks that end a request. A callback that the contract names in none of its fields therefore counts as one that says "cut short".

A return value speaks of some moment of its call, and a callback of the moment at which it comes. A statement is false if it holds at no such moment. If the data of a request ends during a call, its margin included, then both answers hold at some moment, and there is no verdict.

A call takes effect at one moment between its entry and its return. A call in a callback can lie inside another call, and then either of the two can have come first. The oracle tries every order, and one that fits is enough. Only when the callback has told the end of a stop, the stop has come first.

| Broken promise | Meaning |
|---|---|
| `said: start accepted, had to be refused`, `said: start refused, had to be accepted` | During the whole call the statement does not hold |
| `said: stop accepted, had to be refused`, `said: stop refused, had to be accepted` | The same for a stop |
| `said: busy, but no request is in work`, `said: idle, but a request is in work` | The same for the answer of a query |
| `said: start refused with another code`, `said: stop refused with another code` | The return value is not the documented one |
| `said: complete, before all data was transferred` | `whole` comes before the last data unit has ended, or data is missing |
| `said: ended early, but nothing stopped it` | `cut` comes for a request that no accepted stop has met |
| `said: ended early, but all data was transferred before the stop` | `cut` comes for a request whose data was on the line before the stop was called |
| `said: flushed, before all data was transferred` | `flushed` comes while data of an earlier request is not yet on the line |
| `said: wrong amount` | The line shows another number of data units |

**Question 3. The end.** Every accepted request has exactly one end, and nothing else has one.

| Broken promise | Meaning |
|---|---|
| `end: never reported` | An accepted request has no end |
| `end: reported more than once` | A request has two ends |
| `end: reported without an open request`, `end: reported for a refused request` | An end belongs to no request |
| `end: stop accepted, never reported` | The end of a stop is missing |
| `end: flushed never reported` | A request that nothing stopped is never followed by `flushed` |
| `end: flushed reported with nothing sent` | `flushed` comes although no request was accepted since it came last, or only requests that a stop has ended without a callback |

Besides these, `no reply` means that the firmware no longer answers. A round gets no verdict if the target could not store all notifications of the driver, and, for a method that judges by the capture, if the capture cannot be read.

Some drivers tell the end of a request in two steps: first that they have taken all its data, so that the caller may go on, and later that the device has transferred everything. The contract names the callbacks of both steps (`taken`, `flushed`). A request that is reported as taken is no longer in work for a start, a stop and a query that answers idle, whatever the line still does; a query may still answer busy while its data moves. Its data has to reach the line all the same.

The documentation does not say everything, and then there is no verdict:

| Open | Consequence |
|---|---|
| A call that the documentation forbids at that moment, or of which it does not say what it does, such as a start while a timer runs | The adapter does not make it. The driver has said nothing |
| What a stop does to the data unit that is on the line at that moment | It may be damaged, and an amount may count it or not |
| What a stop does to data that the driver has reported as taken | It may be missing |
| A value that is `null` in the contract | Nothing that needs it is judged. Without the return value of a refusal (`full`, or `idle` of a stop) an accepted call is never wrong. With `capacity` `null` an accepted start is never wrong, and a refused one only if no request is in work. If `reports` is `null`, the oracle tries its three readings, and one that fits is enough |

## Comparison of five methods

The three parts need to know what the device does with each request. Each method has its own source of that knowledge: the driver's own reports, the computed timing, or the capture. With it, a method saves cases by state coverage or not, and places calls by key moments or not. Each method is its own code: it makes its own cases, judges by its own evidence and decides when its run ends, and no method uses what another one found. They share the bench, the contract and the rules of the oracle. `random` and `theoretical` run without the observer. The firmware starts again before every round, so that no round depends on the one before. With the same seed all five begin with the same 8 cases.

| Method | `--method` | Saved cases and state coverage | Calls placed by key moments | Judged with the capture |
|---|---|---|---|---|
| Random | `random` | No | No | No: return values and callbacks alone. Question 1 is not asked, and for question 2 a request is in work until the driver tells its end |
| Theoretical | `theoretical` | No | From the computed timing | No: the computed timing, return values and callbacks. Question 1 is not asked |
| Observation | `observation` | No | No | Yes |
| State | `state` | Yes | No | Yes |
| Full | `full` | Yes | Measured, and computed for another size or clock rate | Yes |

| Pair | The two differ in |
|---|---|
| Random and Observation | The judging alone: both run the same random cases |
| Observation and State | Saved cases and state coverage |
| State and Full | The placing of calls by key moments |
| Theoretical and Full | Computed against measured, in placing and in judging; and saved cases |

The computed timing is this: a request begins with its call and takes the time that the test case gives for its size, a fixed number of clock periods and a number for each data unit; after an accepted stop the data unit that has begun completes, and no more follow. The device makes a clock from a whole number of CPU cycles, so a computed time can be off by half a cycle for each clock: 0.5 µs for 8 bytes. When during the call the data begins, theory does not say. The Theoretical method draws a random case and places one of its calls next to a computed key moment; for the length of a call it takes that of the last call of the same kind.

No method is judged by the evidence of another one. Whether an alarm is a problem of the driver is decided by the audit below, the same for every method, and the methods are compared by the problems that it confirms:

| Measure | Count |
|---|---|
| Problems found | Confirmed problems among the alarms of the method |
| False alarms | Alarms of the method that are no problem |
| Missed problems | Confirmed problems that the method did not report |
| State coverage | State combinations that the method reached, as its own evidence tells them. By the reports alone the data of a request moves until its end is told and has ended after it, so only the cells S4, S8 and S9 are reached |
| Tests to the first problem | Cases until the first alarm of the method that is a confirmed problem |

## Contract

Each field of a contract gives the meaning of a value of the record at one stage of the life of a request. The fields are in README Section 3.1.

A language model writes the contract. It reads what a caller of the driver can read: the documentation files, and of the source files the comments and declarations without the function bodies. The macros of the headers stay, and so do the bodies inside a C++ class, so some code comes with them (README Section 3.2). It gives a quotation for every value. The contract is used as the model wrote it. Two checks follow:

| Check | Finds |
|---|---|
| `python -m host.contracts check` | A quotation that does not stand in the documentation, a wrong form |
| Audit of the alarms | A wrong reading of the documentation: its alarms count as false alarms |

## From an alarm to a problem

| Step | Command or place |
|---|---|
| 1. The documentation says what the contract says, and the record of the round shows the broken promise | `python -m host.audit` |
| 2. The alarm comes back at the same moments, cycle by cycle | `python -m host.sweep` |
| 3. A change of the driver alone removes it | One file in `patches` |
| 4. With all patches of the driver no alarm is left | Campaign on the patched build |
| 5. A program with nothing but the driver and its framework shows it too | `firmware/minimal/<driver>` and `python -m host.minimal`: ten programs of seven frameworks, each with the calls of one problem at every delay of a range |

One patch is one problem: each is the smallest change that removes its alarms, and none can be left out.
