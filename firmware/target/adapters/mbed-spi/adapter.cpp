/* Mbed OS, class SPI: 0 SPI::transfer without a receive buffer, 1
 * SPI::abort_all_transfers. SPI2 with data out on PB_15, data in on PB_14 and the clock
 * on PB_10, no select line, 8 bits, mode 0, transfers by interrupts.
 *
 * Each transfer hands over a callback for SPI_EVENT_ALL that carries the buffer of its
 * request. C is SPI_EVENT_COMPLETE, E is SPI_EVENT_ERROR or SPI_EVENT_RX_OVERFLOW, O is
 * any other event. All three name the request, and the driver tells no amount. If one
 * call of the callback brings several letters, they come in the order C, E, O.
 *
 * Call 0 returns the return value of the driver. Call 1 returns 0, because the driver
 * returns nothing.
 *
 * Not made: none. The documentation forbids neither call at any moment or in any place:
 * it names the class "Thread safe" and says nothing against a call in a callback or with
 * interrupts masked.
 */
#include "../../stacks/mbed/mbed_adapter.h"

static SPI spi(PB_15, PB_14, PB_10);

/* The event is a set of flags. A call without any flag counts as another event. */
static void on_event(uint8_t *data, int event)
{
	bool complete = event & SPI_EVENT_COMPLETE;
	bool failed = event & (SPI_EVENT_ERROR | SPI_EVENT_RX_OVERFLOW);
	bool other = event == 0 || (event & ~SPI_EVENT_ALL);

	if (complete && (failed || other)) {
		bench_also('C', data, -1);
	}
	if (failed && other) {
		bench_also('E', data, -1);
	}
	bench_note(other ? 'O' : failed ? 'E' : 'C', data, -1);
}

static int32_t transfer(uint8_t *data, uint32_t size)
{
	return spi.transfer(data, size, nullptr, 0, callback(on_event, data), SPI_EVENT_ALL);
}

static int32_t abort_all(uint8_t *data, uint32_t size)
{
	spi.abort_all_transfers();
	return 0;
}

const adapter_call adapter_calls[] = { transfer, abort_all };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

int adapter_init(void)
{
	/* The first call of format sets up the pins, so the pull-up comes after it. */
	spi.format(8, 0);
	pin_mode(PB_15, PullUp);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	spi.frequency(hz);
	return 0;
}
