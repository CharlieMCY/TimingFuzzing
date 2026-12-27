/* The adapter of Driver_USART3, the USART driver of the pack CMSIS-Driver_STM32
 * on USART3 (Driver_USART.h).
 *
 * The calls, in the order of the contract:
 *   ARM_USART_Send                           Send(data, size)
 *   ARM_USART_Control(ARM_USART_ABORT_SEND)  Control(ARM_USART_ABORT_SEND, 0)
 *   ARM_USART_GetStatus: tx_busy             GetStatus()
 * Send and Control return a status code, which is the number. The number of
 * GetStatus is 1 if the field tx_busy of its result is set, 0 if not.
 *
 * The notifications are bits of the event that the driver passes to its callback
 * ARM_USART_SignalEvent, here signal_event: ARM_USART_EVENT_SEND_COMPLETE stands
 * for the bit ARM_USART_EVENT_SEND_COMPLETE, ARM_USART_EVENT_TX_COMPLETE for the
 * bit ARM_USART_EVENT_TX_COMPLETE. If both bits are set,
 * ARM_USART_EVENT_SEND_COMPLETE goes to core_also. The event names no request and
 * reports no number: the buffer is 0, the number of data units -1.
 *
 * The only call that is not made is ARM_USART_Send while a send operation is
 * open: from a call of Send that returns no error until the callback tells
 * ARM_USART_EVENT_SEND_COMPLETE or ARM_USART_Control(ARM_USART_ABORT_SEND) is
 * called. Of ARM_USART_Send the documentation says: "During the operation it is
 * not allowed to call this function again or any other data transfer function
 * when in synchronous mode."
 */
#include <stdbool.h>
#include <stddef.h>

#include "Driver_USART.h"

#include "adapter.h"

static const char send_complete[] = "ARM_USART_EVENT_SEND_COMPLETE";
static const char tx_complete[] = "ARM_USART_EVENT_TX_COMPLETE";

extern ARM_DRIVER_USART Driver_USART3;

/* A send operation is open. */
static bool sending;

static void signal_event(uint32_t event)
{
	const char *last = NULL;

	if (event & ARM_USART_EVENT_SEND_COMPLETE) {
		sending = false;
		last = send_complete;
	}
	if (event & ARM_USART_EVENT_TX_COMPLETE) {
		if (last)
			core_also(last, NULL, -1);
		last = tx_complete;
	}
	if (last)
		core_note(last, NULL, -1);
}

static int32_t send(uint8_t *data, uint32_t size)
{
	int32_t ret;

	if (sending)
		return ADAPTER_NOT_MADE;
	sending = true;
	ret = Driver_USART3.Send(data, size);
	if (ret < 0)
		sending = false;
	return ret;
}

static int32_t abort_send(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	sending = false;
	return Driver_USART3.Control(ARM_USART_ABORT_SEND, 0);
}

static int32_t tx_busy(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	return Driver_USART3.GetStatus().tx_busy ? 1 : 0;
}

const adapter_call adapter_calls[] = {
	send,
	abort_send,
	tx_busy,
};

const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	sending = false;
}

int adapter_init(void)
{
	if (Driver_USART3.Initialize(signal_event) < 0 ||
	    Driver_USART3.PowerControl(ARM_POWER_FULL) < 0)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	if (Driver_USART3.Control(ARM_USART_MODE_ASYNCHRONOUS | ARM_USART_DATA_BITS_8 |
				  ARM_USART_PARITY_NONE | ARM_USART_STOP_BITS_1 |
				  ARM_USART_FLOW_CONTROL_NONE, hz) < 0 ||
	    Driver_USART3.Control(ARM_USART_CONTROL_TX, 1) < 0)
		return -1;
	return 0;
}
