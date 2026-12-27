/* Adapter of the UART driver of ChibiOS for sending on USART3, the driver
 * UARTD3, with its transmit line on PB10.
 *
 * uartStartSend is uartStartSend(&UARTD3, size, data), which returns nothing:
 * 0. uartStopSend is uartStopSend(&UARTD3): the number of data frames not
 * transmitted that it returns becomes 0, and UART_ERR_NOT_ACTIVE, (size_t)-1,
 * becomes -1. In a callback of the driver and with interrupts masked, that is
 * with IPSR, PRIMASK or BASEPRI not 0, the two calls are uartStartSendI and
 * uartStopSendI, of which hal_uart.c says: "This function has to be invoked
 * from a lock zone."
 *
 * txend1_cb and txend2_cb are the callbacks of these names in the UARTConfig.
 * They pass only the driver: core_note gets no buffer and no number.
 *
 * uartStartSend is not made from a start that is made until the txend1_cb or
 * the uartStopSend after it: the transmitter state machine of hal_uart.dox
 * has no uartStartSend() out of TX_ACTIVE, and "any transition not explicitly
 * shown in the following diagram has to be considered an error and shall be
 * captured by an assertion (if enabled)."
 */
#include "hal.h"

#include "adapter.h"

static const char note_txend1[] = "txend1_cb";
static const char note_txend2[] = "txend2_cb";

/* A start is made, and neither its txend1_cb nor a stop has come since. */
static volatile bool tx_open;

static void txend1(UARTDriver *uartp)
{
	(void)uartp;
	tx_open = false;
	core_note(note_txend1, NULL, -1);
}

static void txend2(UARTDriver *uartp)
{
	(void)uartp;
	core_note(note_txend2, NULL, -1);
}

static UARTConfig config = {
	.txend1_cb = txend1,
	.txend2_cb = txend2,
	.speed = 115200,
	.cr1 = 0,	/* 8 data bits, no parity */
	.cr2 = 0,	/* 1 stop bit */
	.cr3 = 0,	/* no flow control */
};

/* In a callback of the driver, or with interrupts masked. */
static bool isr_or_masked(void)
{
	return __get_IPSR() != 0U || __get_PRIMASK() != 0U ||
	       __get_BASEPRI() != 0U;
}

static int32_t start_send(uint8_t *data, uint32_t size)
{
	if (tx_open)
		return ADAPTER_NOT_MADE;
	tx_open = true;
	if (isr_or_masked())
		uartStartSendI(&UARTD3, size, data);
	else
		uartStartSend(&UARTD3, size, data);
	return 0;
}

static int32_t stop_send(uint8_t *data, uint32_t size)
{
	size_t left;

	(void)data;
	(void)size;
	tx_open = false;
	if (isr_or_masked())
		left = uartStopSendI(&UARTD3);
	else
		left = uartStopSend(&UARTD3);
	if (left == UART_ERR_NOT_ACTIVE)
		return (int32_t)left;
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
	tx_open = false;
}

int adapter_init(void)
{
	palSetPadMode(GPIOB, 10U, PAL_MODE_ALTERNATE(7U) |
		      PAL_STM32_OTYPE_PUSHPULL | PAL_STM32_OSPEED_HIGHEST |
		      PAL_STM32_PUPDR_PULLUP);
	if (uartStart(&UARTD3, &config) != HAL_RET_SUCCESS)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	config.speed = hz;
	if (uartStart(&UARTD3, &config) != HAL_RET_SUCCESS)
		return -1;
	return 0;
}
