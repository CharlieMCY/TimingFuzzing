# Bench Protocol

Messages between the host and the two boards. They are the same for every driver.

Each target firmware build tests one driver. Its build name, `<adapter>-<version>`, is the second field of the target's `PING` reply: for example `hal-spi-tx-1.13.5`. The adapter (a folder in `firmware/target/adapters`) defines the calls and the letters of the notifications.

## Ports and signals

Each board has one control serial port: 921600 baud, 8N1, no flow control. The pin test of `host/wirecheck.py` uses the shell of another target firmware at 115200 baud. The peripheral under test runs at the clock rate of the round.

| Observer input | Signal | On the Pandora |
|---|---|---|
| Channel 1, PC6 | Output under test | PB10: USART3 TX, SPI2 clock, TIM2 output, or a pin that a DMA transfer writes |
| Channel 2, PC7 | Marker, changes its level at the entry and at the return of each test call | PB12 |
| Channel 3, PC8 | Second line of the output under test | PB15: SPI2 data |
| Channel 4, PC9 | Output under test | PB9: CAN1 transmit, or TIM4 output |

Target times are CPU cycles of the DWT cycle counter, 80 MHz. Observer times are ticks of its capture timer, 16 MHz.

## One round

1. **Arm.** For a method that uses the observer, the host sends `ARM` to the observer with the channels of the round: the marker and the lines of the driver, each with the level at which its line rests. The observer pulls these inputs to their levels and starts to capture their edges ([observer.md](observer.md#signals)).
2. **Request.** The host sends `RUN` to the target with a list of calls: which call, its size, and the gap before it.
3. **Calls.** The target makes the calls one after the other, each in one of three places (below). The marker changes its level in the instruction before the target notes the time of an entry, and in the instruction after it notes the time of a return. No interrupt runs between an edge and its note.
4. **Data.** The buffer of call i, counted from 0, holds 256 bytes: a first value, then values that each differ from the one before by a number that only this call has (`first` and `add` in [bench.c](../firmware/target/core/bench.c)). No value comes twice in a buffer. A data unit on the output therefore names its place, and two in a row name their call.
5. **Notifications.** Each notification that the adapter passes on, a callback that tells the end of a request, is stored with its time: at most 64 in a round, the others are only counted.
6. **Reply.** After the settle time the target sends all returns and notifications in one `R` line.
7. **Capture.** For a method that uses the observer, the host reads the edges of these channels with `GET`. The first `GET` stops the capture.
8. **Judge.** The host saves the request, the reply and the capture before it judges them ([method.md](method.md)), so a round can be judged again.

| Place of a call | When it is made |
|---|---|
| Main program | Its gap after the return of the call before; for the first call, after the start of the round |
| Main program, interrupts masked | The same. Interrupts are off for the last part of the gap and during the call, as in a critical section |
| Callback | In the first callback of the driver after the entry of the call before, its gap after the time of the notification that this callback passes on, the last thing that the adapter does in it. This can be while the call before still runs. After a call with size 0, a stop or a query, it is the first callback after its return: no documentation says what a call does while a stop still runs. If no callback comes within the settle time, the main program makes the call |

## Lines

- Requests and replies are ASCII lines that end in LF.
- Fields are separated by one space. Numbers are decimal.
- A request has at most 320 bytes before its LF. A reply has at most 4096 bytes.
- A board sends nothing but replies: one line for each request. The one exception is `ERR 0 INIT`, which the target sends once after a start if its driver did not start.
- Every reply ends with a space, `*` and the CRC-16 of the text before the space, as four uppercase hexadecimal digits. The CRC is CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, check value 0x29B1. Example: `O 2 f767 16000000 4 *A41C`. The rest of this document leaves the checksum out.
- The host treats a reply without a valid checksum as lost. Requests that give the same result when repeated (`PING`, `PINS`, `MARK`, `GET`) can be sent again, and so can `ARM` before the round has started. The host also sends again a `RESET` that got `ERR 0 RX_ERROR`, up to three times, and a `RUN` with the same round ID, up to five times in all: after `ERR 0 RX_ERROR`, and after a lost `R` line if the target still answers `PING`, then after a `RESET`, because the round may have run. Requests carry no checksum: an `R` line repeats the round ID.
- One round runs at a time. Round IDs run from 1 to 2147483647 and increase with each round; a `RUN` that is sent again keeps its ID.

| Input on a board | Action | Reply |
|---|---|---|
| CR | Ignored | None |
| Ctrl+C (0x03) | Discards the partial request | None |
| Empty line | None | None |
| Request longer than 320 bytes | Discards the request | `ERR 0 TOO_LONG` at its LF |
| Request with a receive error: overrun, framing or noise | Discards the request | `ERR 0 RX_ERROR` at its LF |

A byte that arrives with a receive error counts as data, also an LF: the request then ends at the next LF, and the request after it is discarded with it.

The firmware clears a USART receive error as soon as it sees it, so reception continues after a glitch on the line. After opening a port the host sends Ctrl+C, so input from before the session cannot join its first request.

## Messages

Values are examples.

| Board | Request | Reply | Meaning |
|---|---|---|---|
| Target | `PING` | `T 2 hal-spi-tx-1.13.5 80000000` | Version of the messages of this board, build name, CPU frequency in Hz |
| Target | `RUN 13 312500 3000 0:8:0:0,1:0:9000:500` | `R 13 2 …` | Round ID, clock rate in Hz (1 to 80000000), settle time in µs (at most 1000000), 1 to 9 calls as `call:size:gap:masked`. Call: index in the adapter's list. Size: 0 to 256 units. Gap: CPU cycles, at most 80000000. Masked: cycles at the end of the gap with interrupts off, at most the gap, 0 for none, or `c` for a call in a callback, not for the first call. The driver gets the clock rate only when it differs from that of the round before |
| Target | `MARK 1` or `MARK 0` | `OK` | Sets the marker level |
| Target | `RESET` | `OK` | Restarts the firmware after the reply |
| Observer | `PING` | `O 2 f767 16000000 4` | Version of the messages of this board, chip, frequency of the capture timer in Hz, number of channels |
| Observer | `PINS` | `P 1 0 0 1` | Levels of the channels 1 to 4 |
| Observer | `ARM 13 1:1 2:0` | `A 13` | Round ID, then each channel to capture as `channel:level`, with the level at which its line rests. Drops the capture before and starts a new one |
| Observer | `GET 13 1 0 64` | `D 13 1 …` | Round ID of the last `ARM`, one of its channels, index of the first edge to send, most edges to send, 1 to 256. Stops the capture |
| Either | Bad request | `ERR 13 RANGE` | Round ID and reason. The ID is 0 when the request has none or it is malformed |

| Error reason | Meaning |
|---|---|
| `RANGE` | A number is outside its range, or the list of calls is malformed. The target answers so to every field of `RUN` that is no number in its range |
| `STATE` | Target: the driver does not accept the clock rate. Observer: the round ID of a `GET` is not that of the last `ARM`, or that `ARM` did not name the channel |
| `INIT` | The driver did not start. Sent once after a reset, without a request |
| `TOO_LONG` | The request is longer than 320 bytes |
| `UNKNOWN` | Unknown command, or wrong number or form of fields: an empty field, a byte that is not printable ASCII, more than 8 fields, or a non-digit in a number of `MARK` or of a request to the observer |
| `RX_ERROR` | The request contained a serial receive error |

In a campaign the host waits for an `R` line 1 s longer than the round can take, 0.3 s for the `PING` after a lost `R` line, 2 s for any other reply of the target and 0.1 s for one of the observer. The wiring check waits 2 s for the observer.

## R line

`R id calls`, then `in out rc callback` for each call, then `lost notifications`, then `kind owner amount cycle` for each notification. All times count from the start of the round.

| Field | Content |
|---|---|
| `in out` | Time just before the call and just after its return |
| `rc` | Return value of the call; -1000: the adapter did not make it (`REFUSED` in [adapter.h](../firmware/target/core/adapter.h)) |
| `callback` | 1: the call was made in a callback |
| `lost` | Number of notifications that did not fit: a round stores at most 64 |
| `kind` | Letter of the notification, defined by the adapter |
| `owner` | Index of the call whose buffer the notification names. -1: it names none |
| `amount` | Data units the notification reports. -1: it reports none |
| `cycle` | Time of the notification |

Example: `R 13 2 31 585 0 0 9616 10030 0 0 0 1 A -1 -1 9950`. Both calls returned 0, and one notification `A` arrived during the second call.

## D line

`D id channel flags start stop total first count data`: the edges of one channel, at most 256 in one line. The host asks again with the next `first` until it has all `total` edges. After a damaged line it asks for half as many edges, for fewer than 64 only when the same request fails again and again, and for twice as many after 200 good replies: the serial converter loses bytes of long lines when the host is busy.

| Field | Content |
|---|---|
| `flags` | Sum of the values below. With any of them the capture is not complete, and the host does not use it |
| `start stop` | Level of the channel when the capture started and when it stopped |
| `total` | Number of edges in the capture |
| `first count` | Index of the first edge in this line, and their number |
| `data` | The edges, each as the ticks since the edge before it on this channel; the first edge as the ticks since the start of the capture. `-` when `count` is 0 |

| Flag | Meaning |
|---|---|
| 1 | The buffer of the channel is full, 16384 edges: later ones are missing. For channel 3 with its edge directions apart, the buffer of one direction is full |
| 2 | An edge came before the one before it was stored |
| 4 | DMA error |
| 8 | The capture ran longer than 8 s, or a note of the counter came half a period late ([observer.md](observer.md#capture)): the times are wrong |

`data` is one text without spaces. Each number takes one or more characters of the alphabet `A` to `Z`, `a` to `z`, `0` to `9`, `+`, `/`, with the values 0 to 63. A character carries 5 bits of the number, the lowest bits first; 32 is added to every character of a number but its last. Example: `F` is 5, `oB` is 8 + 32 * 1 = 40, `gjE` is 0 + 32 * 3 + 1024 * 4 = 4192.
