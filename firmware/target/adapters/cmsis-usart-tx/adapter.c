/* CMSIS-Driver USART: 0 Send, 1 Control with ARM_USART_ABORT_SEND, 2 GetStatus.
 * Device Driver_USART3. B is ARM_USART_EVENT_SEND_COMPLETE, C is
 * ARM_USART_EVENT_TX_COMPLETE, O is any other event; no event names a request or an
 * amount. Send and Control return the return value of the driver, GetStatus returns
 * the flag tx_busy of the status.
 *
 * Not made: Send while an earlier send operation has neither completed nor been
 * aborted. "During the operation it is not allowed to call this function again or
 * any other data transfer function when in synchronous mode." The synchronous mode
 * is a condition for the other functions only.
 */
#include <stdatomic.h>
#include <stddef.h>

#include "Driver_USART.h"

#include "../../stacks/cmsis/cmsis.h"

extern ARM_DRIVER_USART Driver_USART3;

/* The request whose send operation runs: Send was called for it, and it has neither
 * failed nor completed nor been aborted. NULL if there is none.
 */
static _Atomic(uint8_t *) sending;

static char letter(uint32_t event)
{
	switch (event) {
	case ARM_USART_EVENT_SEND_COMPLETE:
		return 'B';
	case ARM_USART_EVENT_TX_COMPLETE:
		return 'C';
	default:
		return 'O';
	}
}

/* Each bit is an event. The lowest is noted first, so B comes before C. */
static void on_event(uint32_t events)
{
	if (events & ARM_USART_EVENT_SEND_COMPLETE) {
		sending = NULL;
	}
	while (events & (events - 1)) { /* more than one is left */
		bench_also(letter(events & -events), NULL, -1);
		events &= events - 1;
	}
	bench_note(letter(events), NULL, -1);
}

static int32_t send(uint8_t *data, uint32_t size)
{
	uint8_t *none = NULL;
	int32_t rc;

	/* Checked and set in one step, because a callback can bring another Send. */
	if (!atomic_compare_exchange_strong(&sending, &none, data)) {
		return REFUSED;
	}
	rc = Driver_USART3.Send(data, size);
	/* A callback can have started the next request by now. */
	if (rc < 0 && sending == data) {
		sending = NULL;
	}
	return rc;
}

static int32_t abort_send(uint8_t *data, uint32_t size)
{
	int32_t rc = Driver_USART3.Control(ARM_USART_ABORT_SEND, 0);

	if (rc >= 0) {
		sending = NULL;
	}
	return rc;
}

static int32_t get_status(uint8_t *data, uint32_t size)
{
	return Driver_USART3.GetStatus().tx_busy;
}

const adapter_call adapter_calls[] = { send, abort_send, get_status };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	sending = NULL;
}

/* The build sets up pins, DMA and interrupts. */
int adapter_init(void)
{
	if (Driver_USART3.Initialize(on_event) < 0 ||
	    Driver_USART3.PowerControl(ARM_POWER_FULL) < 0) {
		return -1;
	}
	return 0;
}

int adapter_speed(uint32_t hz)
{
	uint32_t settings = ARM_USART_MODE_ASYNCHRONOUS | ARM_USART_DATA_BITS_8 |
			    ARM_USART_PARITY_NONE | ARM_USART_STOP_BITS_1 |
			    ARM_USART_FLOW_CONTROL_NONE;

	if (Driver_USART3.Control(settings, hz) < 0 ||
	    Driver_USART3.Control(ARM_USART_CONTROL_TX, 1) < 0) {
		return -1;
	}
	return 0;
}
