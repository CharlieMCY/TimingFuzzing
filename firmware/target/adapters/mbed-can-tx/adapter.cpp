/* CAN of Mbed OS, sending frames: 0 RawCAN::write. CAN1 with RX on PB_8 and TX on PB_9,
 * in the mode CAN::LocalTest. C is the callback of CAN::TxIrq; it names neither a
 * request nor an amount. The call returns the return value of the driver.
 *
 * Not made: nothing. The documentation excludes several threads that use one instance
 * ("can be used in single threaded CAN"); the bench calls from one thread and from
 * interrupts. It says nothing against a write in a callback or with interrupts masked,
 * and its example writes in the callback of a Ticker.
 */
#include <atomic>

#include "../../stacks/mbed/mbed_adapter.h"

#include "drivers/RawCAN.h"

static RawCAN *controller;

/* Identifier of the next frame. The controller sends the lowest one first, so it rises
 * from call to call. It is atomic because a call can interrupt another one.
 */
static std::atomic<unsigned> next_id;

static void on_tx(void)
{
	bench_note('C', NULL, -1);
}

static int32_t write_frame(uint8_t *data, uint32_t size)
{
	return controller->write(CANMessage(next_id++, data, size, CANData, CANStandard));
}

const adapter_call adapter_calls[] = { write_frame };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	next_id = 0;
}

int adapter_init(void)
{
	static RawCAN device(PB_8, PB_9);

	controller = &device;
	controller->attach(on_tx, CAN::TxIrq);
	return controller->mode(CAN::LocalTest) == 1 ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	if (controller->frequency(hz) != 1) {
		return -1;
	}
	/* The documentation does not say that a new rate keeps the mode: set it again. */
	return controller->mode(CAN::LocalTest) == 1 ? 0 : -1;
}
