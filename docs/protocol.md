# Bench Protocol

Messages between the host and the two boards. The [example](../README.md#example-zephyr-stm32-uart-driver) defines the target's test calls and the fields of its result.

Each target firmware build tests one driver. Its build name, `<framework>-<class>-<version>`, is the second field of the target's `PING` reply: for example `zephyr-uart-fixed`. The driver class decides the parameters of `RUN` and the fields of the `R` line; this document gives them for class `uart`.

## Ports and signals

Each board has one control serial port: 115200 baud, 8N1, no flow control. The target's test port (example: USART3 TX on PB10) runs at the baud rate of the round, 57600 or 115200.

| Observer input | Signal | Example |
|---|---|---|
| Channel 1, PC6 | Output under test | USART3 TX, PB10 |
| Channel 2, PC7 | Marker, high during each test call | GPIO, PB12 |

Target times are CPU cycles of the DWT cycle counter. Observer times are counts of a 16-bit timer at 4 MHz: 0.25 µs per count, wrapping every 16.384 ms.

## One round

1. **Arm.** The host sends `ARM` to the observer. The observer starts both capture channels, then replies with the round ID.
2. **Run.** The host sends `RUN` to the target. The target prepares the data and the test port, waits until its control port has been quiet for 500 µs, and starts timing.
3. **Call A.** The target sets the marker high, makes call A, and sets the marker low when the call returns. The transfer continues in the background. Example: `uart_tx` starts a DMA transfer to USART3, which sends the bytes on PB10.
4. **Call B.** At the planned time the target reads the state of transfer A, then wraps call B in a second marker pulse.
5. **Collect.** The observer records 11 ms from the first marker edge. The target replies with its software result 12 ms after the start of call A. The host then reads the raw edge times of the round from the observer with `GET`.
6. **Judge.** The host saves the requests and both replies before it computes timing and checks the data and completion events, so a changed analysis can process the same round again.

## Lines

- Requests and replies are ASCII lines that end in LF.
- Fields are separated by one space. Numbers are decimal.
- A request has at most 96 bytes before its LF. A reply has at most 4096 bytes.
- A board sends nothing but replies: one line for each request.
- Every reply ends with a space, `*` and the CRC-16 of the text before the space, as four uppercase hexadecimal digits. The CRC is CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, check value 0x29B1. Example: `O 1 f767 4000000 *E07F`. The rest of this document leaves the checksum out.
- The host treats a reply without a valid checksum as lost. Requests that give the same result when repeated (`PING`, `PINS`, `MARK`, `GET`) can be sent again; other requests fail. Requests carry no checksum: replies echo their round ID and parameters.
- One round runs at a time. Round IDs run from 1 to 2147483647 and increase with each round.

| Input on a board | Action | Reply |
|---|---|---|
| CR | Ignored | None |
| Ctrl+C (0x03) | Discards the partial request | None |
| Empty line | None | None |
| Request longer than 96 bytes | Discards the request | `ERR 0 TOO_LONG` at its LF |
| Request with a receive error: overrun, framing or noise | Discards the request | `ERR 0 RX_ERROR` at its LF |

The firmware clears a USART receive error as soon as it sees it, so reception continues after a glitch on the line. After opening a port the host sends Ctrl+C, so input from before the session cannot join its first request.

## Messages

Values are examples.

| Board | Request | Reply | Meaning |
|---|---|---|---|
| Target | `PING` | `T 1 zephyr-uart-fixed 80000000` | Protocol version, build name, CPU frequency in Hz |
| Observer | `PING` | `O 1 f767 4000000` | Protocol version, chip, timer frequency in Hz |
| Target | `MARK 1` or `MARK 0` | `OK` | Sets the marker level. Any other value: `ERR 0 RANGE` |
| Observer | `PINS` | `P 1 0` | Levels of channel 1 and channel 2 |
| Observer | `ARM 11` | `A 11` | Clears the buffers and starts both capture channels. Automatic runs send `ARM 11 AUTO` |
| Target | `CAL 11` | `C 11 100003` | Marker pulse of about 100000 CPU cycles; replies with its measured length in cycles |
| Target | `SKEW 12` | `C 12 100003` | Both signals change at once in opposite directions, to measure the timing difference between the two channels |
| Target | `RUN 13 8 115200 0` | `R 13 …` | Round ID, length of A in bytes, test baud rate, B delay in CPU cycles. Delay 0 makes call A only |
| Observer | `GET 13` | `D 13 …` | Edge times of the round. Readable again until the next successful `ARM` |
| Target | `BOOT` | `BOOT_OK zephyr-uart-fixed 17 67108864` | Build name, boot count, raw reset cause saved at boot |
| Either | Bad request | `ERR 13 RANGE` | Round ID and reason. The ID is 0 when the request has none or it is malformed |

| Error reason | Meaning |
|---|---|
| `RANGE` | A number is outside its range |
| `STATE` | The request does not fit the board's state, for example `GET` for a round that was not recorded |
| `TOO_LONG` | The request is longer than 96 bytes |
| `UNKNOWN` | Unknown command, or wrong number or form of fields: an empty field, a byte that is not printable ASCII, more than 8 fields, or a non-digit in a number |
| `RX_ERROR` | The request contained a serial receive error |

## Timeouts

The host waits 2 s for a complete reply. The observer may print the numbers of a `D` line one by one: 3200 characters take about 278 ms. After `ARM id` the observer waits 30 s for the first marker edge, for tests by hand. After `ARM id AUTO` it waits 1 s. The reply format is the same.

## Target result: R line, class `uart`

`R id n baud delay rcA rcB actualB left dmat tc flags k`, followed by k events of three fields each: `kind len cycle`. Cycle values count from the DWT value just before call A.

| Field | Content |
|---|---|
| `n baud delay` | Length of A, test baud rate and planned B delay, as requested |
| `rcA rcB` | Return values of the calls. 0 means accepted. Busy is the `-EBUSY` of that version, usually -16 |
| `actualB` | Cycle just before call B, kept apart from the planned delay |
| `left dmat tc` | Read just before call B: DMA remaining count, USART transmit DMA enable bit, USART transmission complete bit |
| `flags` | Bitwise OR. 1: event array full. 2: planned time missed. 4: callback timeout. 8: events left from the previous round or from an unknown buffer. 16: cycle counter fault |
| `k` and events | At most 8 events. `kind`: `AD` or `BD` for A or B done, `AX` or `BX` for A or B aborted, `UN` for an unknown source. `len` in bytes |

With delay 0, `rcB actualB left dmat tc` are `NA`. Example: `R 13 8 115200 0 0 NA NA NA NA NA 0 1 AD 8 56000`: A was accepted, and one completion event of 8 bytes arrived.

## Observer result: D line

`D id flags nt ng`, followed by nt raw counts of channel 1 edges, then ng raw counts of channel 2 edges. Each count is 0 to 65535.

| Flag | Meaning |
|---|---|
| 1 | Timeout waiting for the first marker edge |
| 2 | Capture overwritten before it was stored |
| 4 | DMA error |
| 8 | Edge array full |
| 16 | Wrong level at the start |
| 32 | Wrong level at the end |
| 64 | Recording window fault |

Example: `D 11 0 0 2 65000 4464`: no channel 1 edges and two channel 2 edges. The counter wrapped between them, so the pulse is 65536 - 65000 + 4464 = 5000 counts wide.
