# Task

Write the adapter of one asynchronous peripheral driver: the file through which a test bench calls the driver on the real chip. The bench calls the driver at chosen moments, from the main program, with interrupts masked, and in callbacks of the driver. It notes every return value and every notification, and it compares them with the documentation. A mistake of the adapter would look like a mistake of the driver. So the adapter does what an application does that keeps to the documentation, and nothing else.

Below you find the set-up of this driver on the board, the interface of the bench, the header that the adapters of this framework share if there is one, and the documentation of the driver without its code.

# Requirements

1. **Calls.** `adapter_calls` holds the calls of the set-up, in its order. Each passes the call on to the driver and returns what the driver returns, unchanged. Where the driver returns nothing, it returns 0. Where the set-up says how an answer becomes a number, it does just that.
2. **Calls that are not made.** The adapter makes a call whenever the documentation allows it or says nothing against it. It does not make a call, and returns `REFUSED`, in two cases only: the documentation forbids the call at that moment or in that place, or the set-up says that it is not made. Where the documentation names another function for a call in a callback or with interrupts masked, the adapter uses that function there.
3. **Notifications.** Every callback and every event of the driver that can report an end goes to `bench_note` with its letter of the set-up, also one that should never come. The note names the request by its buffer if the notification tells which request it means; otherwise it passes `NULL`. It gives the amount if the notification tells one, otherwise -1. `bench_note` is the last thing in the callback, because the bench can make the next call of the driver in it. If one callback tells several things, all but the last go to `bench_also`.
4. **Order.** Requests that wait in the device at the same time leave it in the order of their calls. If the device chooses among them by an identifier or a priority, the adapter gives them identifiers or priorities that keep this order.
5. **Records.** The adapter keeps a record of its own only where a requirement needs one. A call can interrupt another one, so what belongs to a request is stored under `bench_request(data)`, and it is stored before the driver is called. `adapter_round` clears all records.
6. **Memory.** What a request hands to the driver stays valid and unchanged until the request has ended.
7. **Nothing of its own.** No critical section around a call, no waiting, no second try, no look at registers of the device, and no function of the driver that neither the set-up nor the initialisation needs.
8. **Set-up.** `adapter_init` prepares pins, clocks, DMA, interrupts and the driver. `adapter_speed` sets the clock rate; the bench calls it between two rounds, while nothing runs, when the rate changes. Both return 0 on success and -1 otherwise. All clocks of the chip, an STM32L496VET6, run at 80 MHz. USART1, the pin PB12 and the cycle counter of the DWT belong to the bench.
9. **Head comment.** It says which function each call is, what each letter stands for, how return values are passed on, and which calls are not made and why. It says nothing about what the documentation promises for the end of a transfer, and nothing about mistakes of the driver.

# Answer

Answer with the file and nothing else: C, or C++ where the set-up says so, with tabs, in the style of the Linux kernel. This is the form, for an invented driver. Its set-up names the calls `plotter_draw`, `plotter_halt` and `plotter_state`, the letters D, F and O and the device "plotter0". Its documentation says: "A drawing must have ended before the next one is started."

```c
/* Plotter: 0 plotter_draw, 1 plotter_halt, 2 plotter_state. Device "plotter0". D is
 * PLOTTER_DONE, F is PLOTTER_FAILED, O is any other event; D and F name the request
 * and its amount. Each call returns the return value of the driver.
 *
 * Not made: plotter_draw while an earlier drawing has neither ended nor been
 * halted. "A drawing must have ended before the next one is started."
 */
#include <stdbool.h>
#include <stddef.h>

#include <plotter.h>

#include "adapter.h"

static struct plotter *plotter;
static volatile bool open; /* a drawing was started, and has neither ended nor been halted */

static void on_event(struct plotter *from, const struct plotter_event *event)
{
	if (event->type == PLOTTER_DONE || event->type == PLOTTER_FAILED) {
		open = false;
		bench_note(event->type == PLOTTER_DONE ? 'D' : 'F', event->lines, event->count);
	} else {
		bench_note('O', NULL, -1);
	}
}

static int32_t draw(uint8_t *data, uint32_t size)
{
	int rc;

	if (open) {
		return REFUSED;
	}
	open = true;
	rc = plotter_draw(plotter, data, size);
	if (rc != 0) {
		open = false;
	}
	return rc;
}

static int32_t halt(uint8_t *data, uint32_t size)
{
	int rc = plotter_halt(plotter);

	if (rc == 0) {
		open = false;
	}
	return rc;
}

static int32_t state(uint8_t *data, uint32_t size)
{
	return plotter_state(plotter);
}

const adapter_call adapter_calls[] = { draw, halt, state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	open = false;
}

int adapter_init(void)
{
	plotter = plotter_open("plotter0", on_event);
	return plotter != NULL ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	return plotter_set_rate(plotter, hz) == 0 ? 0 : -1;
}
```
