/* DMA of Zephyr, memory to memory: 0 dma_config and, if that returned 0, dma_start;
 * 1 dma_stop; 2 dma_get_status. Device dma1, channel 1. C is the callback with
 * DMA_STATUS_COMPLETE, E the callback with a status below 0, B the callback with any
 * other status; each names the request, by the user data of its configuration, and
 * gives no amount.
 *
 * Call 0 returns the return value of dma_config if that is not 0, else that of
 * dma_start. Call 1 returns that of dma_stop. Call 2 returns 1 if the status says busy,
 * 0 if not, and a negative return value of dma_get_status as it is.
 *
 * Not made: dma_start after a dma_config that did not return 0: "the channel must be
 * configured beforehand". All other calls are made at every moment and in every place,
 * because the documentation says nothing against it.
 */
#include <stdint.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/dma.h>

#include <stm32_ll_bus.h>
#include <stm32_ll_gpio.h>

#include "adapter.h"

#define CHANNEL 1
#define UNIT_WORDS 64 /* words in a data unit */

/* What the transfers send to GPIOB->BSRR, one row for each data unit: PB10 goes up with
 * the first word and down with the 33rd, the others change nothing. A transfer takes as
 * many rows as it has units, from the first on. The buffer of a request only names it,
 * because it has no room for more than one unit.
 */
static const uint32_t words[ADAPTER_SIZE_MAX][UNIT_WORDS] = {
	[0 ... ADAPTER_SIZE_MAX - 1] = {
		[0] = GPIO_BSRR_BS10,
		[UNIT_WORDS / 2] = GPIO_BSRR_BR10,
	},
};

static const struct device *const dma = DEVICE_DT_GET(DT_NODELABEL(dma1));

/* What a start hands to the driver, under the number of its request. */
static struct request {
	struct dma_config config;
	struct dma_block_config block;
} requests[ADAPTER_REQUESTS];

static void on_event(const struct device *dev, void *user_data, uint32_t channel, int status)
{
	char letter;

	if (status == DMA_STATUS_COMPLETE) {
		letter = 'C';
	} else if (status < 0) {
		letter = 'E';
	} else {
		letter = 'B';
	}
	bench_note(letter, user_data, -1);
}

static int32_t start(uint8_t *data, uint32_t size)
{
	struct request *request = &requests[bench_request(data)];
	int rc;

	request->block = (struct dma_block_config){
		.source_address = (uint32_t)words,
		.dest_address = (uint32_t)&GPIOB->BSRR,
		.block_size = size * sizeof(words[0]),
		.source_addr_adj = DMA_ADDR_ADJ_INCREMENT,
		.dest_addr_adj = DMA_ADDR_ADJ_NO_CHANGE,
	};
	request->config = (struct dma_config){
		.channel_direction = MEMORY_TO_MEMORY,
		.source_data_size = sizeof(uint32_t),
		.dest_data_size = sizeof(uint32_t),
		.source_burst_length = sizeof(uint32_t),
		.dest_burst_length = sizeof(uint32_t),
		.block_count = 1,
		.head_block = &request->block,
		.user_data = data,
		.dma_callback = on_event,
	};

	rc = dma_config(dma, CHANNEL, &request->config);
	if (rc != 0) {
		return rc;
	}
	return dma_start(dma, CHANNEL);
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	return dma_stop(dma, CHANNEL);
}

static int32_t state(uint8_t *data, uint32_t size)
{
	struct dma_status status = {0};
	int rc = dma_get_status(dma, CHANNEL, &status);

	if (rc < 0) {
		return rc;
	}
	return status.busy ? 1 : 0;
}

const adapter_call adapter_calls[] = { start, stop, state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	memset(requests, 0, sizeof(requests));
}

int adapter_init(void)
{
	/* Low before it becomes an output, so that it starts without an edge. */
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);
	LL_GPIO_ResetOutputPin(GPIOB, LL_GPIO_PIN_10);
	LL_GPIO_SetPinOutputType(GPIOB, LL_GPIO_PIN_10, LL_GPIO_OUTPUT_PUSHPULL);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_10, LL_GPIO_MODE_OUTPUT);

	return device_is_ready(dma) ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	return hz == SystemCoreClock ? 0 : -1;
}
