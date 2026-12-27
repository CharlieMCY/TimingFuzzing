/* Adapter of RawCAN of Mbed OS: CAN1 with its transmit line on PB9 and its
 * receive line on PB8, in loopback mode (CAN::LocalTest).
 *
 * RawCAN::write is RawCAN::write() with a CANMessage: a data frame with the
 * `size` data bytes of the buffer and an identifier of 11 bits, the value of
 * the data. Its return value, 0 or 1, is passed on as it is.
 *
 * CAN::TxIrq is the function attached by CAN::attach() with the type
 * CAN::TxIrq. It names no request and reports no number of data bytes.
 *
 * Every call is made: the documentation forbids none.
 */
#include <stdint.h>
#include <new>

#include "drivers/RawCAN.h"
#include "hal/pinmap.h"

extern "C" {
#include "adapter.h"
}

static const char note_tx_irq[] = "CAN::TxIrq";

alignas(mbed::RawCAN) static unsigned char can_room[sizeof(mbed::RawCAN)];
static mbed::RawCAN *can;

static void on_tx_irq(void)
{
	core_note(note_tx_irq, nullptr, -1);
}

static int32_t call_write(uint8_t *data, uint32_t size)
{
	mbed::CANMessage msg(data[0], data, (unsigned char)size, CANData, CANStandard);

	return can->write(msg);
}

const adapter_call adapter_calls[] = { call_write };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	can = new (can_room) mbed::RawCAN(PB_8, PB_9);
	pin_mode(PB_8, PullUp);
	if (can->mode(mbed::CAN::LocalTest) != 1)
		return -1;
	can->attach(mbed::callback(on_tx_irq), mbed::CAN::TxIrq);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return can->frequency((int)hz) == 1 ? 0 : -1;
}
