/*
 * Adapter of the SPI driver of Zephyr on SPI2.
 *
 * spi_transceive_cb: spi_transceive_cb() with the buffer as the only
 * transmit buffer, no receive buffer, transfer_ended() as callback and the
 * buffer as userdata. Its return value, 0 or a negative errno, is passed on
 * as it is.
 *
 * transfer_ended() gives each name with the buffer from userdata:
 * "spi_callback_t == 0": the result is 0.
 * "spi_callback_t < 0": the result is negative.
 *
 * In the callback, which runs in an interrupt, spi_transceive_cb is not made
 * and returns ADAPTER_NOT_MADE. spi.h at SPI_LOCK_ON: "For chaining
 * asynchronous transactions, use the RTIO submit path (@ref spi_iodev_submit)
 * rather than re-entering transceive from the completion callback, which may
 * run in ISR context." spi_iodev_submit is not used there: it needs RTIO, and
 * its requests give no spi_callback_t.
 */
#include <zephyr/device.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>

#include "adapter.h"

static const char note_result_zero[] = "spi_callback_t == 0";
static const char note_result_negative[] = "spi_callback_t < 0";

static void transfer_ended(const struct device *dev, int result, void *data)
{
	if (result == 0)
		core_note(note_result_zero, data, -1);
	else if (result < 0)
		core_note(note_result_negative, data, -1);
}

static const struct device *const spi_dev = DEVICE_DT_GET(DT_NODELABEL(spi2));

/*
 * Mode 0, 8 bits, the highest first. adapter_speed() writes a new speed into
 * the other one: "Changes to fields in the structure may not be detected."
 */
static struct spi_config spi_cfgs[2] = {
	[0 ... 1] = {
		.operation = SPI_OP_MODE_CONTROLLER | SPI_WORD_SET(8) |
			     SPI_TRANSFER_MSB,
	},
};
static struct spi_config *spi_cfg = &spi_cfgs[0];

/*
 * A call can wait for the bus while the request before it is open: the calls
 * take turns with the two spi_buf.
 */
static struct spi_buf tx_bufs[2];
static const struct spi_buf_set tx_sets[2] = {
	{ .buffers = &tx_bufs[0], .count = 1 },
	{ .buffers = &tx_bufs[1], .count = 1 },
};
static unsigned int next_buf;

static int32_t call_spi_transceive_cb(uint8_t *data, uint32_t size)
{
	unsigned int i = next_buf;

	if (k_is_in_isr())
		return ADAPTER_NOT_MADE;
	next_buf = i ^ 1;
	tx_bufs[i].buf = data;
	tx_bufs[i].len = size;
	return spi_transceive_cb(spi_dev, spi_cfg, &tx_sets[i], NULL,
				 transfer_ended, data);
}

const adapter_call adapter_calls[] = {
	call_spi_transceive_cb,
};
const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	next_buf = 0;
}

int adapter_init(void)
{
	return device_is_ready(spi_dev) ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	struct spi_config *other;

	other = spi_cfg == &spi_cfgs[0] ? &spi_cfgs[1] : &spi_cfgs[0];
	other->frequency = hz;
	spi_cfg = other;
	return 0;
}
