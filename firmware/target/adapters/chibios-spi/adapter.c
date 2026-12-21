/* SPI (v2) of ChibiOS: 0 spiStartSend, 1 spiStopTransfer, which gets NULL for the
 * counter of frames that are left. In a callback and with interrupts masked these are
 * spiStartSendI and spiStopTransferI, inside a lock zone. Device SPID2. C is data_cb,
 * E is error_cb; neither names a request or an amount. Each call returns the return
 * value of the driver.
 *
 * Not made: spiStartSend and spiStartSendI while SPID2.state is SPI_ACTIVE. The diagram
 * of the states shows them only from SPI_READY and SPI_COMPLETE, and "any transition
 * not explicitly shown in the following diagram has to be considered an error".
 *
 * Not made: spiStopTransferI while SPID2.state is not SPI_ACTIVE. The diagram does not
 * show it, and the function "Stops the ongoing SPI operation." Only spiStopTransfer
 * adds "if any".
 */
#include <stddef.h>

#include "../../stacks/chibios/chibios.h"

static void on_data(SPIDriver *spip)
{
	bench_note('C', NULL, -1);
}

static void on_error(SPIDriver *spip)
{
	bench_note('E', NULL, -1);
}

/* The driver keeps a pointer to it, so it changes only while the driver is stopped.
 * There is no select line, and so no slave to select.
 */
static SPIConfig config = {
	.circular = false,
	.slave = false,
	.data_cb = on_data,
	.error_cb = on_error,
	.cr2 = SPI_CR2_DS_2 | SPI_CR2_DS_1 | SPI_CR2_DS_0,
};

static int32_t start_send(uint8_t *data, uint32_t size)
{
	syssts_t zone;
	msg_t msg;

	if (SPID2.state == SPI_ACTIVE) {
		return REFUSED;
	}
	if (!class_i_only()) {
		return spiStartSend(&SPID2, size, data);
	}
	zone = osalSysGetStatusAndLockX();
	msg = spiStartSendI(&SPID2, size, data);
	osalSysRestoreStatusX(zone);
	return msg;
}

static int32_t stop_transfer(uint8_t *data, uint32_t size)
{
	syssts_t zone;
	msg_t msg;

	if (!class_i_only()) {
		return spiStopTransfer(&SPID2, NULL);
	}
	if (SPID2.state != SPI_ACTIVE) {
		return REFUSED;
	}
	zone = osalSysGetStatusAndLockX();
	msg = spiStopTransferI(&SPID2, NULL);
	osalSysRestoreStatusX(zone);
	return msg;
}

const adapter_call adapter_calls[] = { start_send, stop_transfer };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

int adapter_init(void)
{
	const uint32_t mode = PAL_MODE_ALTERNATE(5) | PAL_STM32_OSPEED_HIGHEST;

	/* As the main program of an application does, unless it has been done already:
	 * halInit() initialises the driver too.
	 */
	if (SPID2.state == SPI_UNINIT) {
		halInit();
		__enable_irq();
	}
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
	(void)RCC->AHB2ENR;
	palSetPadMode(GPIOB, 10, mode | PAL_STM32_PUPDR_PULLDOWN); /* clock */
	palSetPadMode(GPIOB, 15, mode | PAL_STM32_PUPDR_PULLUP); /* data out */
	return adapter_speed(312500);
}

int adapter_speed(uint32_t hz)
{
	uint16_t cr1;

	switch (hz) {
	case 312500: /* 80 MHz / 256 */
		cr1 = SPI_CR1_BR_2 | SPI_CR1_BR_1 | SPI_CR1_BR_0;
		break;
	case 625000: /* 80 MHz / 128 */
		cr1 = SPI_CR1_BR_2 | SPI_CR1_BR_1;
		break;
	default:
		return -1;
	}
	spiStop(&SPID2);
	config.cr1 = cr1;
	return spiStart(&SPID2, &config) == HAL_RET_SUCCESS ? 0 : -1;
}
