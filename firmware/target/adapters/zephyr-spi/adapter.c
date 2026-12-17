/* Zephyr asynchronous SPI, controller, transmit only: 0 spi_transceive_cb. */
#include <zephyr/kernel.h>
#include <zephyr/drivers/spi.h>

#include "adapter.h"

#define REQUESTS 8u

static const struct device *const dut = DEVICE_DT_GET(DT_NODELABEL(spi2));
static struct spi_config config[2];
static unsigned now;

/* C: result 0, E: result below 0. The callback names the request by user data. */
static void on_end(const struct device *dev, int result, void *user)
{
	bench_note(result == 0 ? 'C' : 'E', user, -1);
}

static int32_t transceive(uint8_t *data, uint32_t size)
{
	static struct spi_buf buf[REQUESTS];
	static struct spi_buf_set set[REQUESTS];
	static unsigned next;
	unsigned i = next++ % REQUESTS;

	buf[i] = (struct spi_buf){ .buf = data, .len = size };
	set[i] = (struct spi_buf_set){ .buffers = &buf[i], .count = 1 };
	return spi_transceive_cb(dut, &config[now], &set[i], NULL, on_end, data);
}

const adapter_call adapter_calls[] = { transceive };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

int adapter_init(void)
{
	return device_is_ready(dut) ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	/* A driver may tell a new configuration by its pointer (spi.h). */
	now ^= 1u;
	config[now] = (struct spi_config){ .frequency = hz,
					   .operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8) };
	return 0;
}
