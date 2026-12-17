# Bench Protocol

Messages between the host and the two boards. They are the same for every driver.

Each target firmware build tests one driver. Its build name, `<adapter>-<version>`, is the second field of the target's `PING` reply: for example `hal-spi-tx-1.13.5`. The adapter (a folder in `firmware/target/adapters`) defines the calls and the letters of the notifications.

## Ports and signals

Each board has one control serial port: 115200 baud, 8N1, no flow control. The peripheral under test runs at the clock rate of the round.

| Observer input | Signal | Example |
|---|---|---|
| Channel 1, PC6 | Output under test | USART3 TX, PB10 |
| Channel 2, PC7 | Marker, high during each test call | GPIO, PB12 |

Target times are CPU cycles of the DWT cycle counter.

## One round

1. **Request.** The host sends `RUN` with a list of calls: which call, its size, and the gap before it.
2. **Calls.** The target makes the calls one after the other. The gap counts from the return of the call before. The marker is high during each call.
3. **Notifications.** Every callback of the driver is stored with its time.
4. **Reply.** After the settle time the target sends all returns and notifications in one `R` line.
5. **Judge.** The host saves the request and the reply before it judges them ([method.md](method.md)), so a round can be judged again.

## Lines

- Requests and replies are ASCII lines that end in LF.
- Fields are separated by one space. Numbers are decimal.
- A request has at most 96 bytes before its LF. A reply has at most 4096 bytes.
- A board sends nothing but replies: one line for each request.
- Every reply ends with a space, `*` and the CRC-16 of the text before the space, as four uppercase hexadecimal digits. The CRC is CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, check value 0x29B1. Example: `O 1 f767 4000000 *E07F`. The rest of this document leaves the checksum out.
- The host treats a reply without a valid checksum as lost. Requests that give the same result when repeated (`PING`, `PINS`, `MARK`) can be sent again. Requests carry no checksum: an `R` line repeats the round ID.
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
| Target | `PING` | `T 1 hal-spi-tx-1.13.5 80000000` | Protocol version, build name, CPU frequency in Hz |
| Target | `RUN 13 312500 3000 0:8:0,1:0:9000` | `R 13 2 …` | Round ID, clock rate in Hz, settle time in µs, 1 to 6 calls as `call:size:gap`. Call: index in the adapter's list. Size: 0 to 64 units. Gap: CPU cycles |
| Target | `MARK 1` or `MARK 0` | `OK` | Sets the marker level |
| Target | `RESET` | `OK` | Restarts the firmware after the reply |
| Observer | `PING` | `O 1 f767 4000000` | Protocol version, chip, timer frequency in Hz |
| Observer | `PINS` | `P 1 0` | Levels of channel 1 and channel 2 |
| Either | Bad request | `ERR 13 RANGE` | Round ID and reason. The ID is 0 when the request has none or it is malformed |

| Error reason | Meaning |
|---|---|
| `RANGE` | A number is outside its range, or the list of calls is malformed |
| `STATE` | The driver does not accept the clock rate |
| `INIT` | The driver did not start. Sent once after a reset, without a request |
| `TOO_LONG` | The request is longer than 96 bytes |
| `UNKNOWN` | Unknown command, or wrong number or form of fields: an empty field, a byte that is not printable ASCII, more than 8 fields, or a non-digit in a number |
| `RX_ERROR` | The request contained a serial receive error |

The host waits 3 s for an `R` line and 2 s for any other reply.

## R line

`R id calls`, then `in out rc` for each call, then `lost notifications`, then `kind owner amount cycle` for each notification. All times count from the start of the round.

| Field | Content |
|---|---|
| `in out` | Time just before the call and just after its return |
| `rc` | Return value of the call |
| `lost` | Number of notifications that did not fit: a round stores at most 48 |
| `kind` | Letter of the notification, defined by the adapter |
| `owner` | Index of the call whose buffer the notification names. -1: it names none |
| `amount` | Data units the notification reports. -1: it reports none |
| `cycle` | Time of the notification |

Example: `R 13 2 31 585 0 9616 10030 0 0 1 A -1 -1 9950`. Both calls returned 0, and one notification `A` arrived during the second call.
