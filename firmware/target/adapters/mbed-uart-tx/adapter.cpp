/* UART transmitter of Mbed OS: 0 SerialBase::write with a callback for
 * SERIAL_EVENT_TX_COMPLETE, 1 SerialBase::abort_write. Device USART3, TX on PB_10.
 * C is the event SERIAL_EVENT_TX_COMPLETE, O is any other event. The callback
 * carries the buffer of its request, so both name the request; it tells no amount.
 * Call 0 returns the return value of the driver. Call 1 returns 0, because
 * abort_write returns nothing.
 *
 * Not made: none. The documentation forbids neither call at any moment or in any
 * place. A write during another one has the documented return value -1, and "It is
 * safe to call abort_write() when there is no on-going transaction."
 */
#include "../../stacks/mbed/mbed_adapter.h"

/* The constructor of SerialBase is protected. This class makes it usable and adds
 * nothing.
 */
class PlainSerial : public mbed::SerialBase {
public:
	PlainSerial(PinName tx, PinName rx, int rate) : SerialBase(tx, rx, rate) {}
};

static PlainSerial *uart;

/* The events are flags: one callback can tell several of them. */
static void on_event(uint8_t *data, int event)
{
	bool complete = (event & SERIAL_EVENT_TX_COMPLETE) != 0;

	if (complete && event != SERIAL_EVENT_TX_COMPLETE) {
		bench_also('O', data, -1);
	}
	bench_note(complete ? 'C' : 'O', data, -1);
}

static int32_t start_write(uint8_t *data, uint32_t size)
{
	return uart->write(data, size, mbed::callback(on_event, data),
			   SERIAL_EVENT_TX_COMPLETE);
}

static int32_t abort_write(uint8_t *data, uint32_t size)
{
	uart->abort_write();
	return 0;
}

const adapter_call adapter_calls[] = { start_write, abort_write };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

int adapter_init(void)
{
	/* This rate holds until the bench calls adapter_speed. */
	static PlainSerial device(PB_10, NC, 115200);

	device.format(8, mbed::SerialBase::None, 1);
	uart = &device;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	uart->baud(hz);
	return 0;
}
