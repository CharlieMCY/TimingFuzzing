/* Adapter of RawCAN of Mbed OS: CAN1 with PB8 as its receive line and PB9 as
 * its transmit line, in loopback mode (CAN::LocalTest).
 *
 * Calls
 *   RawCAN::write  write() of the RawCAN object with a CANMessage: a data
 *                  frame (CANData) with an identifier of 11 bits
 *                  (CANStandard) that is the value of the data, and size
 *                  data bytes from the buffer. write() returns 1 or 0, and
 *                  the adapter returns that number.
 *
 * Notifications
 *   CAN::TxIrq     the callback that attach() sets for CAN::TxIrq. It gets no
 *                  argument, so core_note() gets 0 and -1.
 *
 * Calls not made: none. The documentation forbids no call in any place and
 * says of no call that it can block.
 */
#include <new>

#include "drivers/RawCAN.h"
#include "hal/pinmap.h"

extern "C" {
#include "adapter.h"
}

static const char NOTE_TX_IRQ[] = "CAN::TxIrq";

alignas(mbed::RawCAN) static unsigned char can_space[sizeof(mbed::RawCAN)];
static mbed::RawCAN *can;

static void tx_irq(void)
{
	core_note(NOTE_TX_IRQ, nullptr, -1);
}

static int32_t rawcan_write(uint8_t *data, uint32_t size)
{
	mbed::CANMessage msg(data[0], data, size, CANData, CANStandard);

	return can->write(msg);
}

const adapter_call adapter_calls[] = {
	rawcan_write,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	can = new (can_space) mbed::RawCAN(PB_8, PB_9);
	pin_mode(PB_8, PullUp);
	if (can->mode(mbed::CAN::LocalTest) != 1)
		return -1;
	can->attach(tx_irq, mbed::CAN::TxIrq);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return can->frequency(hz) == 1 ? 0 : -1;
}
