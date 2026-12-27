# Task

Write the adapter of one driver: the files through which a test bench calls the driver on the real chip. The bench makes the calls of the driver at chosen moments: in the main program, with interrupts masked, and in callbacks of the driver. It records every return value and every notification, and compares them with the contract of the driver, which states what the documentation promises. A mistake of the adapter would look like a mistake of the driver. So the adapter does what an application does that keeps to the documentation, and nothing else.

Below you find the contract of the driver, the hardware that the driver uses on the board, the files with which the bench builds the adapters of the driver's framework, the interface of the bench, and the documentation of the driver: its manual page, or its header or source file without the code.

# Terms

- Request: the work that the driver does after a call has returned. A call is accepted, and the request is open. Its data goes onto the line, one data unit after the other. It ends when all of its data is on the line, or when a stop ends it early. The driver tells the caller.
- Data unit: a byte on a serial line or a bus, a data byte of a frame, a time in which the line of a timer is high. The size of a request is its number of data units.
- Start: a call that opens a request. Stop: a call that ends the open requests early. Query: a call that asks whether a request is open.
- Notification: a callback, an event or a signal by which the driver tells the caller something about a request.

# Rules

1. **Calls.** `adapter_calls` holds the calls of the contract, in its order. Each makes its call of the driver once, with the buffer and the size that it gets, and returns the return value of the driver as one number, by the tables below. A start hands over the buffer itself: `size` data units, which all hold the same value, the value of the data of the request. Where the driver takes the data inside a structure of its own, the adapter fills that structure from the buffer. Where the hardware below says what a request hands over, or what the value of its data stands for, the adapter follows it. Where a call has an option that a request does not need, such as a time limit, the adapter switches it off.
2. **Calls that are not made.** The adapter makes a call whenever the documentation allows it or says nothing against it. It does not make a call, and returns `ADAPTER_NOT_MADE`, in three cases only: the documentation forbids the call at that moment or in that place; the documentation says that the call can block, and the place is one with interrupts masked or a callback that runs in an interrupt; or the hardware below says that the call is not made in that place. Where the documentation names another function for a call in a callback or with interrupts masked, the adapter uses that function there.
3. **Notifications.** Each notification that the contract names goes to `core_note` under exactly that name. A name with a condition, such as `name < 0`, is given when the number that the callback passes meets the condition. A notification that the contract does not name is not passed on. `core_note` gets the buffer of the request if the notification tells which request it means, by itself or by something that the start has returned for the request, such as the number of a mailbox; otherwise 0, and the number of data units if the notification reports one, otherwise -1. It is the last thing that the adapter does in the callback, because the bench can make the next call of the driver in it. If one callback tells several things, all but the last go to `core_also`.
4. **Names.** Each name of a notification is defined once, as a constant string at the head of the file, and used by that constant.
5. **Records.** The adapter keeps a record of its own only where a rule needs one. A call can be made in a callback and so inside another call: a record is written before the driver is called. `adapter_round` clears all records.
6. **Memory.** What a request hands to the driver stays valid and unchanged until the request has ended.
7. **Nothing of its own.** No critical section around a call, no waiting, no second try, no look at registers of the device, and no function of the driver that neither a call of the contract nor the set-up needs. What the hardware below asks of the adapter is the one exception.
8. **Set-up.** `adapter_init` prepares pins, clocks, DMA, interrupts and the driver for the hardware below. `adapter_speed` sets the clock rate of the peripheral: the baud rate of a serial line, the bit rate of a bus, the count rate of a timer. The bench calls it between two rounds, while no request is open. Both return 0 on success and -1 otherwise. A pin that the driver does not drive all the time gets a pull to the level at which its line rests.
9. **The chip.** An STM32L496VET6 whose clocks all run at 80 MHz. USART1 with PA9 and PA10, the pin PB12 and the cycle counter of the DWT belong to the bench.
10. **Head comment.** The head comment of the source file says which function each call is, how its return value becomes a number, which notification each name stands for, and which calls are not made and why, with the sentence of the documentation. It says nothing about what the documentation promises for the end of a request, and nothing about mistakes of the driver.

# Calls and return values

A call of the contract is named in one of three forms:

| Form | The call |
|---|---|
| `f` | The function `f` |
| `f(X)` | The function `f` with the command `X` |
| `f: v` | The function `f`, whose return value is the field or flag `v` of its result |

A return value is passed on as one number:

| The call | The number |
|---|---|
| Returns a status code | That code |
| Returns nothing | 0 |
| Tells success by a number that is no status code, such as the bytes it has taken or the number of a mailbox | 0 for success, a failure as it is returned |
| Returns -1 and gives the reason in `errno` | The negated `errno` |
| Is named `f: v` | 1 if `v` is set, 0 if not |

# Answer

Write the files of the adapter into the current folder, which is empty: its source file, and each other file that the files of the bench take from the folder of an adapter, if the adapter needs it. What the files of the bench already set up is not set up again. C is written with tabs, in the style of the Linux kernel. The source file has this order: the head comment, the includes, the names of the notifications, the callbacks, the calls, `adapter_calls` and `adapter_call_count`, then `adapter_round`, `adapter_init` and `adapter_speed`.

Then build the adapter with the command at the end of this text. It prints the errors and the warnings of the build. Correct the files and build again until the build has neither. You can read and write only the files of the current folder, and run only this command.
