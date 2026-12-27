/*
 * Adapter of the DMA driver of Zephyr (dma.h) with channel 1 of DMA1, the
 * first channel of st,stm32-dma-v2. A request of `size` data units is a
 * transfer from memory to memory in words of 32 bits, one word a burst, from
 * `words` to GPIOB->BSRR, whose address stays the same. A data unit is 64
 * words: the first GPIO_BSRR_BS10, the 33rd GPIO_BSRR_BR10, the others 0.
 * The buffer that a start gets is not handed over. Each size has its own
 * configuration, filled in adapter_init() and not changed afterwards. User
 * data, the half completion callback and circular mode are off. PB10 is a
 * push-pull output, low from adapter_init() on. adapter_speed() succeeds
 * only for the rate of the clock of DMA1.
 *
 * dma_start: dma_config() with the configuration of the size ("the channel
 *	must be configured beforehand"), then dma_start(). The number is the
 *	status code of dma_config() if it is not 0, otherwise that of
 *	dma_start().
 * dma_stop: dma_stop(), its status code.
 * dma_get_status: busy: dma_get_status(), 1 if `busy` of its result is set,
 *	0 if not; a negative status code as it is returned.
 *
 * Notifications: the dma_callback_t of the configuration. With user data
 * NULL and always the same channel it names no request: core_note() gets 0
 * and -1.
 * "dma_callback_t == 0": the callback with status 0.
 * "dma_callback_t < 0": the callback with a negative status.
 * Other statuses are not passed on.
 *
 * No call is left unmade: dma.h marks dma_start(), dma_stop() and
 * dma_get_status() "@isr_ok" and says nothing against dma_config() in a
 * callback or with interrupts masked.
 */
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/clock_control.h>
#include <zephyr/drivers/clock_control/stm32_clock_control.h>
#include <zephyr/drivers/dma.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/util.h>
#include <soc.h>

#include "adapter.h"

static const char note_whole[] = "dma_callback_t == 0";
static const char note_cut[] = "dma_callback_t < 0";

#define DMA_NODE	DT_NODELABEL(dma1)
#define CHANNEL		1
#define UNIT_WORDS	64

struct transfer {
	struct dma_config config;
	struct dma_block_config block;
};

static const struct device *const dma = DEVICE_DT_GET(DMA_NODE);
static uint32_t words[ADAPTER_SIZE_MAX * UNIT_WORDS];
static struct transfer transfers[ADAPTER_SIZE_MAX + 1];

static void transfer_callback(const struct device *dev, void *user_data,
			      uint32_t channel, int status)
{
	if (status == 0)
		core_note(note_whole, NULL, -1);
	else if (status < 0)
		core_note(note_cut, NULL, -1);
}

static int32_t call_dma_start(uint8_t *data, uint32_t size)
{
	int ret = dma_config(dma, CHANNEL, &transfers[size].config);

	if (ret)
		return ret;
	return dma_start(dma, CHANNEL);
}

static int32_t call_dma_stop(uint8_t *data, uint32_t size)
{
	return dma_stop(dma, CHANNEL);
}

static int32_t call_dma_get_status_busy(uint8_t *data, uint32_t size)
{
	struct dma_status status = { 0 };
	int ret = dma_get_status(dma, CHANNEL, &status);

	if (ret < 0)
		return ret;
	return status.busy ? 1 : 0;
}

const adapter_call adapter_calls[] = {
	call_dma_start,
	call_dma_stop,
	call_dma_get_status_busy,
};
const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
}

int adapter_init(void)
{
	const struct device *gpiob = DEVICE_DT_GET(DT_NODELABEL(gpiob));
	uint32_t i;

	if (!device_is_ready(dma) || !device_is_ready(gpiob))
		return -1;
	if (gpio_pin_configure(gpiob, 10, GPIO_OUTPUT_LOW))
		return -1;

	for (i = 0; i < ADAPTER_SIZE_MAX; i++) {
		words[i * UNIT_WORDS] = GPIO_BSRR_BS10;
		words[i * UNIT_WORDS + 32] = GPIO_BSRR_BR10;
	}

	for (i = 0; i <= ADAPTER_SIZE_MAX; i++) {
		struct transfer *t = &transfers[i];

		t->block.source_address = (uintptr_t)words;
		t->block.dest_address = (uintptr_t)&GPIOB->BSRR;
		t->block.block_size = i * UNIT_WORDS * sizeof(uint32_t);
		t->block.source_addr_adj = DMA_ADDR_ADJ_INCREMENT;
		t->block.dest_addr_adj = DMA_ADDR_ADJ_NO_CHANGE;
		t->config.channel_direction = MEMORY_TO_MEMORY;
		t->config.source_data_size = sizeof(uint32_t);
		t->config.dest_data_size = sizeof(uint32_t);
		t->config.source_burst_length = sizeof(uint32_t);
		t->config.dest_burst_length = sizeof(uint32_t);
		t->config.block_count = 1;
		t->config.head_block = &t->block;
		t->config.dma_callback = transfer_callback;
	}
	return 0;
}

int adapter_speed(uint32_t hz)
{
	struct stm32_pclken clock = STM32_CLOCK_INFO(0, DMA_NODE);
	uint32_t rate;

	if (clock_control_get_rate(DEVICE_DT_GET(STM32_CLOCK_CONTROL_NODE),
				   (clock_control_subsys_t)&clock, &rate))
		return -1;
	return hz == rate ? 0 : -1;
}
