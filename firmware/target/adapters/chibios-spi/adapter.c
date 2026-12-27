/* Adapter of the SPI driver of ChibiOS (SPI v2) for SPID2: SPI2 as master,
 * which only sends.
 *
 * Calls, in the main program / in a callback of the driver or with interrupts
 * masked:
 *   spiStartSend     spiStartSend(&SPID2, size, data) /
 *                    spiStartSendI(&SPID2, size, data)
 *   spiStopTransfer  spiStopTransfer(&SPID2, NULL) /
 *                    spiStopTransferI(&SPID2, NULL)
 * spiStartSend() and spiStopTransfer() are of the class @api, which is not for
 * a lock zone or an interrupt handler; their variants of the class @iclass
 * are for both, and the data callback "allows chaining another transfer using
 * I-Class APIs". The counter of frames not yet transferred is not asked for
 * (NULL). Each call returns a status code (msg_t): that code is the number.
 *
 * Notifications, each passed with 0 and -1, as a callback gets only the
 * driver:
 *   data_cb   the operation data callback, data_cb of SPIConfig
 *   error_cb  the operation error callback, error_cb of SPIConfig
 *
 * Calls that are not made:
 *   spiStartSend while a request is open, from a start that the driver has
 *   accepted to the next data_cb or error_cb, or to the next stop that the
 *   driver has accepted: "any transition not explicitly shown in the
 *   following diagram has to be considered an error", and the diagram has a
 *   start only in SPI_READY and SPI_COMPLETE, none in SPI_ACTIVE.
 */
#include <stdbool.h>
#include <stdint.h>

#include "hal.h"
#include "adapter.h"

static const char note_data_cb[] = "data_cb";
static const char note_error_cb[] = "error_cb";

/* Whether a request is open, as the head comment says. */
static volatile bool request_open;

static void on_data(SPIDriver *spip)
{
	(void)spip;
	request_open = false;
	core_note(note_data_cb, 0, -1);
}

static void on_error(SPIDriver *spip)
{
	(void)spip;
	request_open = false;
	core_note(note_error_cb, 0, -1);
}

/* SPI2 as master: the clock low at rest and the data valid at its rising edge
 * (CPOL 0, CPHA 0), 8 bits, the highest first; adapter_speed() sets BR.
 */
static SPIConfig config = {
	.circular = false,
	.slave = false,
	.data_cb = on_data,
	.error_cb = on_error,
	.cr1 = 0U,
	.cr2 = SPI_CR2_DS_2 | SPI_CR2_DS_1 | SPI_CR2_DS_0,
};

/* A call in a callback of the driver, which runs in an interrupt handler, or
 * with interrupts masked.
 */
static bool use_iclass(void)
{
	return __get_IPSR() != 0U || __get_PRIMASK() != 0U ||
	       __get_BASEPRI() != 0U;
}

static int32_t start_send(uint8_t *data, uint32_t size)
{
	msg_t msg;

	if (request_open)
		return ADAPTER_NOT_MADE;
	request_open = true;
	if (use_iclass())
		msg = spiStartSendI(&SPID2, size, data);
	else
		msg = spiStartSend(&SPID2, size, data);
	if (msg != HAL_RET_SUCCESS)
		request_open = false;
	return msg;
}

static int32_t stop_transfer(uint8_t *data, uint32_t size)
{
	bool was_open = request_open;
	msg_t msg;

	(void)data;
	(void)size;
	request_open = false;
	if (use_iclass())
		msg = spiStopTransferI(&SPID2, NULL);
	else
		msg = spiStopTransfer(&SPID2, NULL);
	if (msg != HAL_RET_SUCCESS)
		request_open = was_open;
	return msg;
}

const adapter_call adapter_calls[] = {
	start_send,
	stop_transfer,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	request_open = false;
}

int adapter_init(void)
{
	palSetPadMode(GPIOB, 10U, PAL_MODE_ALTERNATE(5U) |
		      PAL_STM32_OTYPE_PUSHPULL | PAL_STM32_OSPEED_HIGHEST |
		      PAL_STM32_PUPDR_PULLDOWN);
	palSetPadMode(GPIOB, 15U, PAL_MODE_ALTERNATE(5U) |
		      PAL_STM32_OTYPE_PUSHPULL | PAL_STM32_OSPEED_HIGHEST |
		      PAL_STM32_PUPDR_PULLUP);
	if (spiStart(&SPID2, &config) != HAL_RET_SUCCESS)
		return -1;
	/* The starts ask for it: "A slave must have been selected using
	 * spiSelect() or spiSelectI()."
	 */
	spiSelect(&SPID2);
	return 0;
}

/* The clock rate is the clock of APB1 divided by 2 to the power of BR + 1; a
 * rate that no BR gives exactly is not set.
 */
int adapter_speed(uint32_t hz)
{
	uint32_t br;

	for (br = 0U; br < 8U; br++) {
		if (((uint64_t)hz << (br + 1U)) == STM32_PCLK1)
			break;
	}
	if (br == 8U)
		return -1;
	config.cr1 = (uint16_t)(br << SPI_CR1_BR_Pos);
	if (spiStart(&SPID2, &config) != HAL_RET_SUCCESS)
		return -1;
	return 0;
}
