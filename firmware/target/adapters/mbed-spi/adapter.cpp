/* Adapter of the SPI class of Mbed OS on SPI2: master, data output PB15, clock
 * PB10, no data input, no select line, 8 bits in mode 0, the highest bit
 * first. adapter_init() creates the SPI object, calls SPI::format(8, 0) and
 * pulls PB10 down and PB15 up, to the levels at which their lines rest.
 * adapter_speed() calls SPI::frequency().
 *
 * Calls:
 *   SPI::transfer             SPI::transfer() with the buffer as Tx buffer of
 *                             `size` bytes, no Rx buffer, a callback bound to
 *                             the buffer and the events SPI_EVENT_ALL. Its
 *                             return value, 0 or -1, is the number.
 *   SPI::abort_all_transfers  SPI::abort_all_transfers(), which returns
 *                             nothing: the number is 0.
 *
 * Notifications, from the event flags with which the driver calls the callback
 * of a transfer:
 *   SPI_EVENT_COMPLETE     SPI_EVENT_COMPLETE is set
 *   SPI_EVENT_ERROR        SPI_EVENT_ERROR is set
 *   SPI_EVENT_RX_OVERFLOW  SPI_EVENT_RX_OVERFLOW is set
 * Each names the buffer to which the callback is bound, and no number of
 * bytes. Of the flags set in one call of the callback, the last in this order
 * goes to core_note() and those before it to core_also().
 *
 * Every call is made in every place: the documentation forbids none of them
 * in a callback or with interrupts masked.
 */
#include <climits>

#include "drivers/SPI.h"
#include "hal/pinmap.h"

extern "C" {
#include "adapter.h"
}

static const char NOTE_COMPLETE[] = "SPI_EVENT_COMPLETE";
static const char NOTE_ERROR[] = "SPI_EVENT_ERROR";
static const char NOTE_RX_OVERFLOW[] = "SPI_EVENT_RX_OVERFLOW";

static const struct {
	int flag;
	const char *name;
} notes[] = {
	{ SPI_EVENT_COMPLETE, NOTE_COMPLETE },
	{ SPI_EVENT_ERROR, NOTE_ERROR },
	{ SPI_EVENT_RX_OVERFLOW, NOTE_RX_OVERFLOW },
};

static mbed::SPI *bus;

/* The callback of a transfer, bound to its buffer. */
static void transfer_event(uint8_t *data, int events)
{
	const char *last = nullptr;

	for (const auto &note : notes) {
		if (!(events & note.flag))
			continue;
		if (last)
			core_also(last, data, -1);
		last = note.name;
	}
	if (last)
		core_note(last, data, -1);
}

static int32_t call_transfer(uint8_t *data, uint32_t size)
{
	return bus->transfer(data, static_cast<int>(size), nullptr, 0,
			     mbed::callback(transfer_event, data), SPI_EVENT_ALL);
}

static int32_t call_abort_all_transfers(uint8_t *, uint32_t)
{
	bus->abort_all_transfers();
	return 0;
}

const adapter_call adapter_calls[] = {
	call_transfer,
	call_abort_all_transfers,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	static mbed::SPI spi2(PB_15, NC, PB_10);

	bus = &spi2;
	bus->format(8, 0);
	pin_mode(PB_10, PullDown);
	pin_mode(PB_15, PullUp);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	if (hz > INT_MAX)
		return -1;
	bus->frequency(static_cast<int>(hz));
	return 0;
}
