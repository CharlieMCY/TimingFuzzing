/* Zephyr DMA, memory to memory: 0 dma_config and dma_start, 1 dma_stop. DMA1
 * channel 1; a data unit is 16 words. The callback names the request by its user
 * data.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/dma.h>

#include "adapter.h"

#define UNIT 16u /* words */
#define CHANNEL 1u

static const struct device *const dut = DEVICE_DT_GET(DT_NODELABEL(dma1));
static uint32_t from[UNIT * ADAPTER_SIZE_MAX], to[UNIT * ADAPTER_SIZE_MAX];

/* C: complete, E: status below 0, B: end of a block. */
static void on_end(const struct device *dev, void *user, uint32_t channel, int status)
{
	bench_note(status == DMA_STATUS_COMPLETE ? 'C' : status < 0 ? 'E' : 'B', user, -1);
}

static int32_t start(uint8_t *data, uint32_t size)
{
	struct dma_block_config block = { .source_address = (uint32_t)from, .dest_address = (uint32_t)to,
					  .block_size = 4u * UNIT * size };
	struct dma_config config = { .channel_direction = MEMORY_TO_MEMORY, .source_data_size = 4,
				     .dest_data_size = 4, .source_burst_length = 1, .dest_burst_length = 1,
				     .block_count = 1, .head_block = &block, .dma_callback = on_end,
				     .user_data = data };
	int rc = dma_config(dut, CHANNEL, &config);

	return rc != 0 ? rc : dma_start(dut, CHANNEL);
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	return dma_stop(dut, CHANNEL);
}

const adapter_call adapter_calls[] = { start, stop };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

int adapter_init(void)
{
	return device_is_ready(dut) ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	return SystemCoreClock == hz ? 0 : -1;
}
