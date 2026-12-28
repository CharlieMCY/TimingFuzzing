/* Adapter of SPI, the SPI master of Mbed OS, on SPI2: clock on PB10, data
 * output on PB15, no data input and no select line; 8 bits in mode 0.
 *
 * Calls, in the order of the contract:
 * - SPI::transfer: transfer(data, size, nullptr, 0, callback, SPI_EVENT_ALL),
 *   the form without an Rx buffer, with a callback that is bound to data. Its
 *   return value, 0 or -1, is the number.
 * - SPI::abort_all_transfers: abort_all_transfers(), which returns nothing: 0.
 *
 * Notifications: the callback of a transfer gets the logical OR of its events.
 * Each flag below that the event holds goes on under its name, with the buffer
 * of that transfer and -1, in the order of the bits; all but the last go to
 * core_also().
 * - SPI_EVENT_ERROR: the flag SPI_EVENT_ERROR.
 * - SPI_EVENT_COMPLETE: the flag SPI_EVENT_COMPLETE.
 * - SPI_EVENT_RX_OVERFLOW: the flag SPI_EVENT_RX_OVERFLOW.
 *
 * No call is left out: the documentation forbids neither call at any moment or
 * in any place, and says of neither that it can block.
 */
#include <climits>

#include "drivers/SPI.h"
#include "hal/pinmap.h"

extern "C" {
#include "adapter.h"
}

static const char note_error[] = "SPI_EVENT_ERROR";
static const char note_complete[] = "SPI_EVENT_COMPLETE";
static const char note_rx_overflow[] = "SPI_EVENT_RX_OVERFLOW";

static mbed::SPI *spi;

/* The callback of each transfer, bound to the buffer of that transfer. */
static void transfer_event(uint8_t *data, int event)
{
	const char *names[3];
	unsigned int count = 0, i;

	if (event & SPI_EVENT_ERROR)
		names[count++] = note_error;
	if (event & SPI_EVENT_COMPLETE)
		names[count++] = note_complete;
	if (event & SPI_EVENT_RX_OVERFLOW)
		names[count++] = note_rx_overflow;
	if (count == 0)
		return;
	for (i = 0; i + 1 < count; i++)
		core_also(names[i], data, -1);
	core_note(names[count - 1], data, -1);
}

static int32_t call_transfer(uint8_t *data, uint32_t size)
{
	return spi->transfer(data, (int)size, nullptr, 0,
			     mbed::callback(transfer_event, data), SPI_EVENT_ALL);
}

static int32_t call_abort_all_transfers(uint8_t *, uint32_t)
{
	spi->abort_all_transfers();
	return 0;
}

const adapter_call adapter_calls[] = { call_transfer, call_abort_all_transfers };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

/* The adapter keeps no records. */
void adapter_round(void)
{
}

int adapter_init(void)
{
	spi = new mbed::SPI(PB_15, NC, PB_10);
	spi->format(8, 0);
	/* Pulls to the levels at which the lines rest. */
	pin_mode(PB_10, PullDown);
	pin_mode(PB_15, PullUp);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	if (hz == 0 || hz > INT_MAX)
		return -1;
	spi->frequency((int)hz);
	return 0;
}
