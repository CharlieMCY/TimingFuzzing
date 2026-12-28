/*
 * Adapter of the DMA driver of Zephyr (zephyr/drivers/dma.h) on channel 1 of
 * DMA1. A request is a transfer from memory to memory in words of 32 bits to
 * GPIOB->BSRR, whose address stays the same; each data unit is 64 words, the
 * first GPIO_BSRR_BS10, the 33rd GPIO_BSRR_BR10, the others 0.
 *
 * Calls:
 * dma_start             dma_config() of the channel with one block of `size`
 *                       data units and the buffer of the call as user data,
 *                       then dma_start(): the status code of dma_config() if
 *                       it is not 0, otherwise that of dma_start().
 * dma_stop              dma_stop(): its status code.
 * dma_get_status: busy  dma_get_status(): 1 if busy is set, 0 if not; a
 *                       negative errno of the call as it is returned.
 *
 * Notifications, by the status that the dma_callback_t of the channel gets,
 * each with the user data of the channel as the buffer and -1:
 * "dma_callback_t == 0"  status 0.
 * "dma_callback_t < 0"   a negative status.
 * Other statuses are not passed on.
 *
 * Every call is made in every place: the documentation marks dma_start,
 * dma_stop and dma_get_status with @isr_ok and says nothing against
 * dma_config in a callback or with interrupts masked.
 */

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/dma.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "adapter.h"

static const char NOTE_WHOLE[] = "dma_callback_t == 0";
static const char NOTE_CUT[] = "dma_callback_t < 0";

#define CHANNEL		1	/* channel 1 of DMA1 */
#define UNIT_WORDS	64	/* words of one data unit */
#define STARTS_MAX	64	/* configurations of a round */

static const struct device *const dma_dev = DEVICE_DT_GET(DT_NODELABEL(dma1));
static const struct device *const gpio_dev = DEVICE_DT_GET(DT_NODELABEL(gpiob));

/* The data units of the largest request, written once by adapter_init(). */
static uint32_t units[ADAPTER_SIZE_MAX][UNIT_WORDS];

/* What each start of a round hands to dma_config(). */
struct transfer {
	struct dma_config config;
	struct dma_block_config block;
};

static struct transfer transfers[STARTS_MAX];
static atomic_t starts;

static void dma_done(const struct device *dev, void *user_data,
		     uint32_t channel, int status)
{
	if (status == 0)
		core_note(NOTE_WHOLE, user_data, -1);
	else if (status < 0)
		core_note(NOTE_CUT, user_data, -1);
}

static int32_t call_start(uint8_t *data, uint32_t size)
{
	struct transfer *t;
	int ret;

	t = &transfers[(uint32_t)atomic_inc(&starts) % STARTS_MAX];
	t->block = (struct dma_block_config){
		.source_address = (uint32_t)(uintptr_t)units,
		.dest_address = (uint32_t)(uintptr_t)&GPIOB->BSRR,
		.block_size = size * sizeof(units[0]),
		.source_addr_adj = DMA_ADDR_ADJ_INCREMENT,
		.dest_addr_adj = DMA_ADDR_ADJ_NO_CHANGE,
	};
	t->config = (struct dma_config){
		.channel_direction = MEMORY_TO_MEMORY,
		.source_data_size = sizeof(uint32_t),
		.dest_data_size = sizeof(uint32_t),
		.source_burst_length = sizeof(uint32_t),
		.dest_burst_length = sizeof(uint32_t),
		.block_count = 1,
		.head_block = &t->block,
		.user_data = data,
		.dma_callback = dma_done,
	};
	ret = dma_config(dma_dev, CHANNEL, &t->config);
	if (ret != 0)
		return ret;
	return dma_start(dma_dev, CHANNEL);
}

static int32_t call_stop(uint8_t *data, uint32_t size)
{
	return dma_stop(dma_dev, CHANNEL);
}

static int32_t call_busy(uint8_t *data, uint32_t size)
{
	struct dma_status status = { 0 };
	int ret;

	ret = dma_get_status(dma_dev, CHANNEL, &status);
	if (ret < 0)
		return ret;
	return status.busy ? 1 : 0;
}

const adapter_call adapter_calls[] = {
	call_start,
	call_stop,
	call_busy,
};
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	atomic_set(&starts, 0);
}

int adapter_init(void)
{
	unsigned int i;

	if (!device_is_ready(dma_dev) || !device_is_ready(gpio_dev))
		return -1;
	if (gpio_pin_configure(gpio_dev, 10, GPIO_OUTPUT_LOW) != 0)
		return -1;
	for (i = 0; i < ADAPTER_SIZE_MAX; i++) {
		units[i][0] = GPIO_BSRR_BS10;
		units[i][UNIT_WORDS / 2] = GPIO_BSRR_BR10;
	}
	return 0;
}

int adapter_speed(uint32_t hz)
{
	/* DMA1 runs on the AHB clock, which the adapter cannot change. */
	return hz == SystemCoreClock ? 0 : -1;
}
