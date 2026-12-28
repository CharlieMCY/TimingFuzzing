/* Adapter of the SPI driver of ChibiOS (SPI v2) for SPI2 as master: frames of
 * 8 bits, the highest bit first, the clock low at rest, the data valid at its
 * rising edge.
 *
 * spiStartSend is spiStartSend(&SPID2, size, data), spiStopTransfer is
 * spiStopTransfer(&SPID2, NULL), as the frames not yet transferred are not
 * needed. In a callback of the driver, where the processor serves an interrupt
 * (IPSR), and with interrupts masked (PRIMASK or BASEPRI), they are
 * spiStartSendI and spiStopTransferI: the documentation marks the functions
 * without I @api and those with I @iclass, and says of the data callback "this
 * allows chaining another transfer using I-Class APIs". Each returns a msg_t
 * status, which is returned as it is.
 *
 * "data_cb" is the callback in the data_cb field of the SPIConfig, "error_cb"
 * the one in its error_cb field. Neither tells a request or a number of
 * frames: core_note gets 0 and -1.
 *
 * spiStartSend is not made from a start that has returned 0 until the next
 * data_cb, error_cb or spiStopTransfer that returns 0: "any transition not
 * explicitly shown in the following diagram has to be considered an error and
 * shall be captured by an assertion (if enabled)", and the diagram has a start
 * only in ready -> active and in complete -> active.
 *
 * adapter_init selects the slave once with spiSelect(), as spiStartSend asks:
 * "A slave must have been selected using @p spiSelect() or @p spiSelectI()."
 * adapter_speed divides PCLK1 by a power of two from 2 to 256; another rate
 * gives -1.
 */
#include "hal.h"
#include "adapter.h"

static const char name_data_cb[] = "data_cb";
static const char name_error_cb[] = "error_cb";

/* Set by a start that returns 0, cleared by data_cb, error_cb and a stop
 * that returns 0.
 */
static volatile bool request_open;

static void spi_data_cb(SPIDriver *spip)
{
	(void)spip;
	request_open = false;
	core_note(name_data_cb, NULL, -1);
}

static void spi_error_cb(SPIDriver *spip)
{
	(void)spip;
	request_open = false;
	core_note(name_error_cb, NULL, -1);
}

static SPIConfig config = {
	.data_cb = spi_data_cb,
	.error_cb = spi_error_cb,
	.cr1 = 0,
	.cr2 = SPI_CR2_DS_2 | SPI_CR2_DS_1 | SPI_CR2_DS_0,
};

/* In a callback of the driver or with interrupts masked. */
static bool iclass_place(void)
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
	if (iclass_place())
		msg = spiStartSendI(&SPID2, size, data);
	else
		msg = spiStartSend(&SPID2, size, data);
	if (msg != HAL_RET_SUCCESS)
		request_open = false;
	return msg;
}

static int32_t stop_transfer(uint8_t *data, uint32_t size)
{
	msg_t msg;

	(void)data;
	(void)size;
	if (iclass_place())
		msg = spiStopTransferI(&SPID2, NULL);
	else
		msg = spiStopTransfer(&SPID2, NULL);
	if (msg == HAL_RET_SUCCESS)
		request_open = false;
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
	palSetPadMode(GPIOB, 10U, PAL_MODE_ALTERNATE(5) |
		      PAL_STM32_OSPEED_HIGHEST | PAL_STM32_PUPDR_PULLDOWN);
	palSetPadMode(GPIOB, 15U, PAL_MODE_ALTERNATE(5) |
		      PAL_STM32_OSPEED_HIGHEST | PAL_STM32_PUPDR_PULLUP);
	if (spiStart(&SPID2, &config) != HAL_RET_SUCCESS)
		return -1;
	spiSelect(&SPID2);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	unsigned int br;

	for (br = 0; br < 8; br++) {
		if (((uint64_t)hz << (br + 1)) == STM32_PCLK1)
			break;
	}
	if (br == 8)
		return -1;
	config.cr1 = br << SPI_CR1_BR_Pos;
	return spiStart(&SPID2, &config) == HAL_RET_SUCCESS ? 0 : -1;
}
