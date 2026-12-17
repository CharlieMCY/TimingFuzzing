/* STM32Cube HAL DMA, memory to memory: 0 HAL_DMA_Start_IT, 1 HAL_DMA_Abort_IT. DMA1
 * channel 1; a data unit is 16 words. The callbacks name no request and no amount.
 */
#include "../hal.h"

#define UNIT 16u /* words */

static DMA_HandleTypeDef dma;
static uint32_t from[UNIT * ADAPTER_SIZE_MAX], to[UNIT * ADAPTER_SIZE_MAX];

static int32_t start(uint8_t *data, uint32_t size)
{
	return HAL_DMA_Start_IT(&dma, (uint32_t)from, (uint32_t)to, UNIT * size);
}

static int32_t start_abort(uint8_t *data, uint32_t size)
{
	return HAL_DMA_Abort_IT(&dma);
}

const adapter_call adapter_calls[] = { start, start_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

static HAL_NOTE('C', on_complete, DMA_HandleTypeDef)
static HAL_NOTE('A', on_abort, DMA_HandleTypeDef)
static HAL_NOTE('E', on_error, DMA_HandleTypeDef)

int adapter_init(void)
{
	if (hal_dma(&dma, DMA1_Channel1, DMA_REQUEST_0, DMA_MEMORY_TO_MEMORY, 4) != 0) {
		return -1;
	}
	dma.XferCpltCallback = on_complete;
	dma.XferAbortCallback = on_abort;
	dma.XferErrorCallback = on_error;
	HAL_IRQ(DMA1_Channel1_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return HAL_RCC_GetHCLKFreq() == hz ? 0 : -1;
}
