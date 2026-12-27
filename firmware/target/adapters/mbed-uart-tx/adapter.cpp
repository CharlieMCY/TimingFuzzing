/* Adapter of SerialBase of Mbed OS: writes on USART3, transmit line PB10, no
 * receive line. The port is a subclass of SerialBase that adds only a public
 * constructor; it keeps the 8 data bits, no parity, 1 stop bit and no flow
 * control that serial_init() sets. adapter_speed() sets the baud rate by
 * SerialBase::baud().
 *
 * SerialBase::write: int SerialBase::write(const uint8_t *buffer, int length,
 * const event_callback_t &callback, int event) with the buffer and the size of
 * the request, on_write_event() as the callback and SERIAL_EVENT_TX_COMPLETE as
 * the event. It returns a status code, 0 or -1, which is the number.
 * SerialBase::abort_write: void SerialBase::abort_write(). It returns nothing:
 * the number is 0.
 *
 * SERIAL_EVENT_TX_COMPLETE: the flag SERIAL_EVENT_TX_COMPLETE in the event that
 * on_write_event() gets. The event names no request: core_note() gets no buffer
 * and no amount.
 *
 * Every call is made in every place: the documentation forbids neither call in
 * a callback or with interrupts masked.
 */
#include <climits>
#include <cstdint>
#include <new>

#include "drivers/SerialBase.h"

extern "C" {
#include "adapter.h"
}

static const char tx_complete[] = "SERIAL_EVENT_TX_COMPLETE";

class tx_port : public mbed::SerialBase {
public:
	tx_port()
		: SerialBase(PB_10, NC, MBED_CONF_PLATFORM_DEFAULT_SERIAL_BAUD_RATE)
	{
	}
};

alignas(tx_port) static unsigned char port_space[sizeof(tx_port)];
static tx_port *port;

static void on_write_event(int event)
{
	if (event & SERIAL_EVENT_TX_COMPLETE)
		core_note(tx_complete, nullptr, -1);
}

static int32_t call_write(uint8_t *data, uint32_t size)
{
	return port->write(data, (int)size, mbed::callback(on_write_event),
			   SERIAL_EVENT_TX_COMPLETE);
}

static int32_t call_abort_write(uint8_t *, uint32_t)
{
	port->abort_write();
	return 0;
}

const adapter_call adapter_calls[] = {
	call_write,
	call_abort_write,
};

const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	port = new (port_space) tx_port;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	if (hz == 0 || hz > INT_MAX)
		return -1;
	port->baud((int)hz);
	return 0;
}
