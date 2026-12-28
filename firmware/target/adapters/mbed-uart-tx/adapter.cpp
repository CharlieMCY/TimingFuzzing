/* Adapter of the asynchronous write of SerialBase of Mbed OS on USART3, with
 * its transmit line on PB10 and no receive line. 8 data bits, no parity, 1 stop
 * bit and no flow control are what the constructor sets. SerialBase can't be
 * instantiated directly: Port derives from it and adds only its constructor.
 *
 * SerialBase::write: write(const uint8_t *buffer, int length,
 * const event_callback_t &callback, int event), with the buffer and the size,
 * the callback write_event() and the event SERIAL_EVENT_TX_COMPLETE. Its return
 * value, 0 or -1, is the number.
 *
 * SerialBase::abort_write: abort_write(). It returns nothing: the number is 0.
 *
 * SERIAL_EVENT_TX_COMPLETE: write_event() with SERIAL_EVENT_TX_COMPLETE set in
 * its event. The event tells neither the request nor a number of bytes.
 *
 * Both calls are made in every place: the documentation forbids neither of them
 * anywhere and says of neither that it can block.
 */
#include "drivers/SerialBase.h"

extern "C" {
#include "adapter.h"
}

static const char TX_COMPLETE[] = "SERIAL_EVENT_TX_COMPLETE";

class Port : public mbed::SerialBase {
public:
	Port(PinName tx, PinName rx, int baud) : SerialBase(tx, rx, baud)
	{
	}
};

static Port *port;

static void write_event(int event)
{
	if (event & SERIAL_EVENT_TX_COMPLETE)
		core_note(TX_COMPLETE, nullptr, -1);
}

static int32_t call_write(uint8_t *data, uint32_t size)
{
	return port->write(data, size, write_event, SERIAL_EVENT_TX_COMPLETE);
}

static int32_t call_abort_write(uint8_t *, uint32_t)
{
	port->abort_write();
	return 0;
}

const adapter_call adapter_calls[] = { call_write, call_abort_write };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

/* The adapter keeps no records. */
void adapter_round(void)
{
}

/* The constructor sets up PB10, the clock of USART3 and the driver. The driver
 * sets up the interrupt of USART3 when a write starts.
 */
int adapter_init(void)
{
	port = new Port(PB_10, NC, MBED_CONF_PLATFORM_DEFAULT_SERIAL_BAUD_RATE);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	port->baud(hz);
	return 0;
}
