/* Zephyr SPI: 0 spi_transceive_cb, transmit only. Device spi2. C is the callback with a
 * result of 0, E the callback with any other result, by the documentation one below 0.
 * Both name the request, by the userdata of its call, and tell no amount. The call
 * returns the return value of the driver.
 *
 * Not made: spi_transceive_cb in a callback that runs in an interrupt, or with
 * interrupts masked, while an earlier request has neither ended nor been rejected. "The
 * functions will block until the bus is available to start the requested transfer", and
 * nothing can block in these places.
 */
#include <stdbool.h>
#include <stddef.h>

#include <zephyr/device.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <soc.h>

#include "adapter.h"

/* Controller, 8 bits, highest bit first. Without SPI_MODE_CPOL and SPI_MODE_CPHA the
 * clock is low at rest, and data is taken at the first edge.
 */
#define OPERATION (SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB)

static const struct device *const spi = DEVICE_DT_GET(DT_NODELABEL(spi2));

/* "Most drivers use pointer comparison to determine whether a passed configuration is
 * different from one used in a previous transaction. Changes to fields in the structure
 * may not be detected." So a new clock rate goes into another structure, the next of
 * these in turn. `cs` stays zero: there is no select line.
 */
static struct spi_config configs[8] = {
	{ .frequency = 1250000, .operation = OPERATION }, /* before any adapter_speed */
};
static unsigned current; /* the configuration that the next transfer takes */

/* What a request hands to the driver, under its number. */
static struct spi_buf bufs[ADAPTER_REQUESTS];
static struct spi_buf_set sets[ADAPTER_REQUESTS];

static atomic_t running; /* a bit for each request that was started, and has not ended */

static void on_end(const struct device *dev, int result, void *data)
{
	atomic_clear_bit(&running, bench_request(data));
	bench_note(result == 0 ? 'C' : 'E', data, -1);
}

/* In an interrupt, or with interrupts masked. */
static bool cannot_block(void)
{
	return k_is_in_isr() || __get_PRIMASK() != 0 || __get_BASEPRI() != 0;
}

static int32_t transceive(uint8_t *data, uint32_t size)
{
	unsigned n = bench_request(data);
	int rc;

	if (cannot_block() && atomic_get(&running) != 0) {
		return REFUSED;
	}
	atomic_set_bit(&running, n);
	bufs[n] = (struct spi_buf){ .buf = data, .len = size };
	sets[n] = (struct spi_buf_set){ .buffers = &bufs[n], .count = 1 };
	rc = spi_transceive_cb(spi, &configs[current], &sets[n], NULL, on_end, data);
	if (rc != 0) {
		atomic_clear_bit(&running, n);
	}
	return rc;
}

const adapter_call adapter_calls[] = { transceive };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	atomic_clear(&running);
}

int adapter_init(void)
{
	return device_is_ready(spi) ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	current = (current + 1) % ARRAY_SIZE(configs);
	configs[current] = (struct spi_config){
		.frequency = hz,
		.operation = OPERATION,
	};
	return 0;
}
