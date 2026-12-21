/* UART transmitter of ChibiOS: 0 uartStartSend, 1 uartStopSend; in a callback and with
 * interrupts masked uartStartSendI and uartStopSendI, inside a lock zone. Device UARTD3.
 * B is txend1_cb, C is txend2_cb, O is rxend_cb, rxchar_cb or rxerr_cb; none of them names
 * a request or an amount. uartStartSend returns nothing, so its call returns 0. The call
 * of uartStopSend returns UART_ERR_NOT_ACTIVE as it is, and 0 for a number of frames.
 *
 * Not made: uartStartSend while an earlier transmission has neither ended nor been
 * stopped. "any transition not explicitly shown in the following diagram has to be
 * considered an error", and the diagram of the transmitter shows uartStartSend() only
 * from TX_IDLE. It shows uartStopSend() from both states, so that call is always made.
 */
#include <stdatomic.h>
#include <stddef.h>

#include "../../stacks/chibios/chibios.h"

/* A transmission was started, and has neither ended nor been stopped. UARTD3.txstate is not
 * enough: between the check and the start in the driver a callback can come, and the bench
 * can start another transmission in it.
 */
static atomic_flag sending = ATOMIC_FLAG_INIT;

static void on_txend1(UARTDriver *uartp)
{
	atomic_flag_clear(&sending);
	bench_note('B', NULL, -1);
}

static void on_txend2(UARTDriver *uartp)
{
	bench_note('C', NULL, -1);
}

static void on_rxend(UARTDriver *uartp)
{
	bench_note('O', NULL, -1);
}

static void on_rxchar(UARTDriver *uartp, uint16_t c)
{
	bench_note('O', NULL, -1);
}

static void on_rxerr(UARTDriver *uartp, uartflags_t e)
{
	bench_note('O', NULL, -1);
}

/* The fields that are left out are 0: 8 data bits, no parity, 1 stop bit, no receiver
 * timeout. The driver keeps the pointer; adapter_speed() fills in the speed.
 */
static UARTConfig config = {
	.txend1_cb = on_txend1,
	.txend2_cb = on_txend2,
	.rxend_cb = on_rxend,
	.rxchar_cb = on_rxchar,
	.rxerr_cb = on_rxerr,
};

static int32_t start_send(uint8_t *data, uint32_t size)
{
	if (UARTD3.txstate != UART_TX_IDLE || atomic_flag_test_and_set(&sending)) {
		return REFUSED;
	}
	if (class_i_only()) {
		syssts_t zone = osalSysGetStatusAndLockX();

		uartStartSendI(&UARTD3, size, data);
		osalSysRestoreStatusX(zone);
	} else {
		uartStartSend(&UARTD3, size, data);
	}
	return 0;
}

static int32_t stop_send(uint8_t *data, uint32_t size)
{
	size_t left;

	if (class_i_only()) {
		syssts_t zone = osalSysGetStatusAndLockX();

		left = uartStopSendI(&UARTD3);
		osalSysRestoreStatusX(zone);
	} else {
		left = uartStopSend(&UARTD3);
	}
	if (left == UART_ERR_NOT_ACTIVE) {
		/* This call can have interrupted a start, so the record stays. */
		return (int32_t)left;
	}
	atomic_flag_clear(&sending);
	return 0;
}

const adapter_call adapter_calls[] = { start_send, stop_send };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	atomic_flag_clear(&sending);
}

int adapter_init(void)
{
	/* halInit() initialises the driver. The bench may have called it already. */
	if (UARTD3.state == UART_UNINIT) {
		halInit();
	}
	palSetPadMode(GPIOB, 10, PAL_MODE_ALTERNATE(7) | PAL_STM32_OSPEED_HIGHEST |
				 PAL_STM32_PUPDR_PULLUP);
	palSetPadMode(GPIOB, 11, PAL_MODE_ALTERNATE(7) | PAL_STM32_PUPDR_PULLUP);
	return adapter_speed(115200); /* a rate to start with; the bench sets its own */
}

int adapter_speed(uint32_t hz)
{
	config.speed = hz;
	return uartStart(&UARTD3, &config) == HAL_RET_SUCCESS ? 0 : -1;
}
