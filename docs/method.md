# Method

The tool looks for timing problems in drivers that work in the background: a call starts a request and returns, and an interrupt reports the end of the request later. It makes calls at chosen moments on the real chip and checks every answer and every report against the documentation of the driver.

[host/method.py](../host/method.py) holds the whole method: test cases, search and oracle. It is the same for every driver. A driver adds two things:

| Part | Place | Content |
|---|---|---|
| Adapter | `firmware/target/adapters/<name>` | The driver's calls and callbacks behind one C interface |
| Contract | `contracts/<name>.json` | What the driver's documentation promises |

## Test cases

A case is 2 to 4 calls, drawn at random from the calls of the contract, with random sizes and a random clock rate. The sizes are spread evenly over their orders of magnitude. The gap before one of the calls changes in each of the 60 rounds of the case; everything else stays the same. Long after the last call, each round makes one more request, which shows whether the driver still works.

## Search

A timing problem needs an interrupt at a certain place inside or next to a call. An interrupt that moves across a call shows in one of two signs:

- the order of the calls, returns and notifications changes;
- a call takes a different time.

Odd rounds try any moment. Even rounds try a moment between two neighbouring moments whose outcomes differ, looking at the two signs by turns. A pair of moments is chosen the more often, the farther apart they lie and the more they differ.

The search uses no threshold and no setting, and knows nothing about the driver.

## Oracle

Two rules. Each broken promise belongs to one of them.

**1. Every answer is right for at least one state the device can be in.** The moment at which a request ends inside the device is not visible, so there is a time in which it may or may not still be open. An answer is wrong only if it is wrong for both.

| Broken promise | Meaning |
|---|---|
| `start accepted, had to be refused` | No more request fits, but the driver takes one |
| `start refused, had to be accepted` | Nothing is open, but the driver refuses a request |
| `stop accepted, had to be refused`, `stop refused, had to be accepted` | The same for a stop |
| `refused with another code` | The return value is not the documented one |

**2. Every accepted request ends exactly once, and what is reported is true.**

| Broken promise | Meaning |
|---|---|
| `no reply` | The firmware no longer answers |
| `never reported` | An accepted request has no end |
| `reported more than once` | A request has two ends |
| `reported without an open request`, `reported for a refused request` | An end belongs to no request |
| `stop accepted, never reported` | The end of a stop is missing |
| `early without a stop` | A request ends early, but nobody stopped it |
| `wrong amount` | The reported amount is not the requested one |
| `reported before it is possible` | The end comes earlier than the clock rate allows |

## Contract

The fields are in README Section 3.1. Each field exists because one of the two rules, or the choice of the test cases, needs it. None describes the inside of a driver or a known problem.

A language model writes the contract. It reads the interface documentation without the code of the driver, so a mistake in the code cannot get into the contract, and it gives a quotation for every value. Three checks follow:

| Check | Finds |
|---|---|
| `python -m host.contracts check` | A quotation that does not stand in the documentation, a wrong form |
| `--method calm` | A promise that the driver breaks even when the calls are far apart |
| Audit of the alarms | A reading of the documentation that only shows when calls meet |

A value that the documentation leaves open is `null`. The oracle then counts only what is wrong in every reading: for `reports` it judges the round three times, and takes the reading with the fewest broken promises.

The shortest duration of a request and the range to test (clock rates, largest size) are set by hand: they come from the format on the wire and are no promise of the driver.

## Comparison

The same cases can run with other ways to choose the moment:

| `--method` | Moments |
|---|---|
| `search` | The search above |
| `random` | Any moment |
| `order`, `took` | The search with one of its two signs |
| `calm` | All calls far apart. An alarm here is a fault of the adapter or the contract, so every new driver starts with this run |

The baseline is a check for crashes, hangs and timeouts on the same rounds: the firmware no longer answers; the last request, long after the others, is refused; or an accepted call never gets its report. It is the usual criterion of fuzzing tools, written for this bench; it is not the program of a publication.

## From an alarm to a problem

| Step | Command or place |
|---|---|
| 1. The documentation says what the contract says, and the round breaks it | `python -m host.audit` |
| 2. The driver keeps its promises when the calls are far apart | `--method calm` |
| 3. The alarm comes back at the same moments, cycle by cycle | `python -m host.sweep` |
| 4. A change of the driver alone removes it | One file in `patches` |
| 5. With all patches of the driver no alarm is left | Campaign on the patched build |
| 6. A program with nothing but the driver shows it too | `python -m host.minimal` |

One patch is one problem: each is the smallest change that removes its alarms, and none can be left out.
