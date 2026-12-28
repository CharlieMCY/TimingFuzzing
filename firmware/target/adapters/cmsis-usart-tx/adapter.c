/* The calls of the USART driver of the pack CMSIS-Driver_STM32 for USART3, made
 * through its access struct Driver_USART3.
 *
 * ARM_USART_Send is Send(data, size), with the buffer itself: size items of
 * uint8_t, the type for 8 data bits. ARM_USART_Control(ARM_USART_ABORT_SEND)
 * is Control(ARM_USART_ABORT_SEND, 0). Both return a status code, which is
 * passed on as it is. ARM_USART_GetStatus: tx_busy is GetStatus(), 1 if its
 * field tx_busy is set and 0 if not.
 *
 * The callback that Initialize registers gets the events as bits of its
 * parameter. "ARM_USART_EVENT_SEND_COMPLETE" stands for the bit
 * ARM_USART_EVENT_SEND_COMPLETE and "ARM_USART_EVENT_TX_COMPLETE" for the bit
 * ARM_USART_EVENT_TX_COMPLETE; the other bits are not passed on. The parameter
 * names no request and no number of items: the buffer is 0, the amount -1. If
 * both bits are set, ARM_USART_EVENT_SEND_COMPLETE goes to core_also() and
 * ARM_USART_EVENT_TX_COMPLETE to core_note().
 *
 * ARM_USART_Send is not made between an accepted ARM_USART_Send, one that
 * returned 0 or more, and ARM_USART_EVENT_SEND_COMPLETE or an accepted
 * ARM_USART_ABORT_SEND: "During the operation it is not allowed to call this
 * function again". Apart from that each call is made in every place: the
 * documentation calls ARM_USART_Send non-blocking and says of no call that it
 * can block or must not be made in a callback or with interrupts masked.
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "Driver_USART.h"

#include "adapter.h"

extern ARM_DRIVER_USART Driver_USART3;

static const char send_complete[] = "ARM_USART_EVENT_SEND_COMPLETE";
static const char tx_complete[] = "ARM_USART_EVENT_TX_COMPLETE";

/* Set from an accepted ARM_USART_Send until ARM_USART_EVENT_SEND_COMPLETE or an
 * accepted abort. A call writes it before it calls the driver.
 */
static atomic_bool sending;

static void usart_event(uint32_t event)
{
	bool send = event & ARM_USART_EVENT_SEND_COMPLETE;
	bool tx = event & ARM_USART_EVENT_TX_COMPLETE;

	if (send) {
		sending = false;
	}
	if (send && tx) {
		core_also(send_complete, NULL, -1);
	}
	if (tx) {
		core_note(tx_complete, NULL, -1);
	} else if (send) {
		core_note(send_complete, NULL, -1);
	}
}

/* ARM_USART_Send */
static int32_t usart_send(uint8_t *data, uint32_t size)
{
	int32_t ret;

	if (atomic_exchange(&sending, true)) {
		return ADAPTER_NOT_MADE;
	}
	ret = Driver_USART3.Send(data, size);
	if (ret < 0) {
		sending = false;
	}
	return ret;
}

/* ARM_USART_Control(ARM_USART_ABORT_SEND) */
static int32_t usart_abort_send(uint8_t *data, uint32_t size)
{
	bool open = atomic_exchange(&sending, false);
	int32_t ret;

	(void)data;
	(void)size;
	ret = Driver_USART3.Control(ARM_USART_ABORT_SEND, 0);
	if (ret < 0 && open) {
		sending = true;
	}
	return ret;
}

/* ARM_USART_GetStatus: tx_busy */
static int32_t usart_tx_busy(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	return Driver_USART3.GetStatus().tx_busy;
}

const adapter_call adapter_calls[] = {
	usart_send,
	usart_abort_send,
	usart_tx_busy,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	sending = false;
}

/* mx_init() has set up USART3, its pin, its DMA channel and its interrupts. */
int adapter_init(void)
{
	if (Driver_USART3.Initialize(usart_event) < 0 ||
	    Driver_USART3.PowerControl(ARM_POWER_FULL) < 0) {
		return -1;
	}
	return 0;
}

/* The baud rate is set with the mode and the frame, 8N1 without flow control.
 * Then the transmitter is enabled, which ARM_USART_Send needs.
 */
int adapter_speed(uint32_t hz)
{
	uint32_t mode = ARM_USART_MODE_ASYNCHRONOUS | ARM_USART_DATA_BITS_8 |
			ARM_USART_PARITY_NONE | ARM_USART_STOP_BITS_1 |
			ARM_USART_FLOW_CONTROL_NONE;

	if (Driver_USART3.Control(mode, hz) < 0 ||
	    Driver_USART3.Control(ARM_USART_CONTROL_TX, 1) < 0) {
		return -1;
	}
	return 0;
}
