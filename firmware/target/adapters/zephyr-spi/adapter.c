/*
 * Adapter of the SPI driver of Zephyr: SPI2 as controller.
 *
 * spi_transceive_cb: spi_transceive_cb() with the spi_config of the speed of
 * the round, the buffer of the request as its one transmit buffer, no receive
 * buffers, result_cb() as callback and the buffer as userdata. It returns a
 * status code, 0 or a negative errno value, which is passed on as it is.
 *
 * Notifications, both from result_cb(), the spi_callback_t, with the buffer
 * from userdata and -1:
 *   "spi_callback_t == 0"  its result is 0
 *   "spi_callback_t < 0"   its result is below 0
 *
 * spi_transceive_cb is not made in an interrupt, in which result_cb() runs,
 * nor with interrupts masked: "Note that asynchronous API calls can still be
 * blocking if the bus is already busy. The functions will block until the bus
 * is available to start the requested transfer." The RTIO submit path, which
 * the description of SPI_LOCK_ON names "for chaining asynchronous
 * transactions", takes no spi_callback_t and does not take the place of the
 * call.
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/spi.h>
#include <cmsis_core.h>

#include "adapter.h"

static const char result_zero[] = "spi_callback_t == 0";
static const char result_negative[] = "spi_callback_t < 0";

static const struct device *const spi = DEVICE_DT_GET(DT_NODELABEL(spi2));

/*
 * The driver may tell a configuration from the one of the transfer before by
 * its address alone: each speed has a struct spi_config of its own, which
 * does not change once it is filled.
 */
#define SPEEDS_MAX 16

static struct spi_config configs[SPEEDS_MAX];
static unsigned int config_count;
static const struct spi_config *config;

/*
 * What a request hands to the driver, twice: a call can come while a request
 * is open.
 */
static struct spi_buf bufs[2];
static const struct spi_buf_set sets[2] = {
	{ .buffers = &bufs[0], .count = 1 },
	{ .buffers = &bufs[1], .count = 1 },
};
static unsigned int next;

static void result_cb(const struct device *dev, int result, void *userdata)
{
	if (result == 0)
		core_note(result_zero, userdata, -1);
	else if (result < 0)
		core_note(result_negative, userdata, -1);
}

static int32_t transceive_cb(uint8_t *data, uint32_t size)
{
	unsigned int i = next;

	if (k_is_in_isr() || __get_PRIMASK() || __get_BASEPRI())
		return ADAPTER_NOT_MADE;
	next ^= 1;
	bufs[i].buf = data;
	bufs[i].len = size;
	return spi_transceive_cb(spi, config, &sets[i], NULL, result_cb, data);
}

const adapter_call adapter_calls[] = {
	transceive_cb,
};
const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	next = 0;
}

int adapter_init(void)
{
	return device_is_ready(spi) ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	unsigned int i;

	for (i = 0; i < config_count; i++) {
		if (configs[i].frequency == hz)
			break;
	}
	if (i == SPEEDS_MAX)
		return -1;
	if (i == config_count) {
		/*
		 * The clock rests low and the data is valid at its rising
		 * edge (neither CPOL nor CPHA); 8 bits, the highest first;
		 * cs stays zero, as there is no select line.
		 */
		configs[i] = (struct spi_config){
			.frequency = hz,
			.operation = SPI_OP_MODE_CONTROLLER |
				     SPI_WORD_SET(8) | SPI_TRANSFER_MSB,
		};
		config_count++;
	}
	config = &configs[i];
	return 0;
}
