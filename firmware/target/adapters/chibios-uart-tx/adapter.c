/* ChibiOS UART driver, transmission on USART3 (UARTD3).
 *
 * Calls. In the main program the @api function is called; with interrupts
 * masked (PRIMASK) and in a callback, which runs in an interrupt (IPSR), the
 * @iclass one, of which the documentation says: "This function has to be
 * invoked from a lock zone."
 * - uartStartSend: uartStartSend() or uartStartSendI() with UARTD3, size and
 *   data. It returns nothing: 0.
 * - uartStopSend: uartStopSend() or uartStopSendI() with UARTD3. The number
 *   of data frames not transmitted: 0; UART_ERR_NOT_ACTIVE, (size_t)-1: -1.
 *
 * Notifications. Both callbacks get only the driver: core_note() gets 0 and
 * -1.
 * - "txend1_cb": the txend1_cb of the UARTConfig.
 * - "txend2_cb": the txend2_cb of the UARTConfig.
 *
 * Not made: uartStartSend from a uartStartSend of the adapter until the next
 * txend1_cb or uartStopSend, the TX_ACTIVE state of hal_uart.dox, whose
 * diagram has uartStartSend() only from TX_IDLE: "any transition not
 * explicitly shown in the following diagram has to be considered an error".
 */
#include "hal.h"

#include "adapter.h"

static const char TXEND1_CB[] = "txend1_cb";
static const char TXEND2_CB[] = "txend2_cb";

/* From a uartStartSend of the adapter until txend1_cb or uartStopSend. */
static volatile bool sending;

static void txend1(UARTDriver *uartp)
{
	(void)uartp;
	sending = false;
	core_note(TXEND1_CB, NULL, -1);
}

static void txend2(UARTDriver *uartp)
{
	(void)uartp;
	core_note(TXEND2_CB, NULL, -1);
}

/* cr1, cr2 and cr3 0: 8 data bits, no parity, 1 stop bit, no flow control. */
static UARTConfig config = {
	.txend1_cb = txend1,
	.txend2_cb = txend2,
};

/* Interrupts masked, or in an interrupt. */
static bool lock_zone(void)
{
	return __get_PRIMASK() != 0U || __get_IPSR() != 0U;
}

static int32_t start_send(uint8_t *data, uint32_t size)
{
	if (sending)
		return ADAPTER_NOT_MADE;
	sending = true;
	if (lock_zone())
		uartStartSendI(&UARTD3, size, data);
	else
		uartStartSend(&UARTD3, size, data);
	return 0;
}

static int32_t stop_send(uint8_t *data, uint32_t size)
{
	size_t n;

	(void)data;
	(void)size;
	sending = false;
	if (lock_zone())
		n = uartStopSendI(&UARTD3);
	else
		n = uartStopSend(&UARTD3);
	if (n == UART_ERR_NOT_ACTIVE)
		return (int32_t)n;
	return 0;
}

const adapter_call adapter_calls[] = {
	start_send,
	stop_send,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	sending = false;
}

int adapter_init(void)
{
	palSetPadMode(GPIOB, 10U, PAL_MODE_ALTERNATE(7U) |
		      PAL_STM32_OTYPE_PUSHPULL | PAL_STM32_OSPEED_HIGHEST |
		      PAL_STM32_PUPDR_PULLUP);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	config.speed = hz;
	if (uartStart(&UARTD3, &config) != HAL_RET_SUCCESS)
		return -1;
	return 0;
}
