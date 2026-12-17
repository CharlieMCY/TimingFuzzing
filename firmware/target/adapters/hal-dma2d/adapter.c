/* STM32Cube HAL DMA2D, memory to memory: 0 HAL_DMA2D_Start_IT, 1 HAL_DMA2D_Abort. A
 * data unit is a line of 16 pixels of 32 bits. The callbacks name no request
 * and no amount.
 */
#include "../hal.h"

#define LINE 16u /* pixels */

static DMA2D_HandleTypeDef dma2d;
static uint32_t from[LINE * ADAPTER_SIZE_MAX], to[LINE * ADAPTER_SIZE_MAX];

static int32_t start(uint8_t *data, uint32_t size)
{
	return HAL_DMA2D_Start_IT(&dma2d, (uint32_t)from, (uint32_t)to, LINE, size);
}

static int32_t start_abort(uint8_t *data, uint32_t size)
{
	return HAL_DMA2D_Abort(&dma2d);
}

const adapter_call adapter_calls[] = { start, start_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

static HAL_NOTE('C', on_complete, DMA2D_HandleTypeDef)
static HAL_NOTE('E', on_error, DMA2D_HandleTypeDef)
HAL_NOTE('O', HAL_DMA2D_CLUTLoadingCpltCallback, DMA2D_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_DMA2D_CLK_ENABLE();
	dma2d.Instance = DMA2D;
	dma2d.Init = (DMA2D_InitTypeDef){ .Mode = DMA2D_M2M, .ColorMode = DMA2D_OUTPUT_ARGB8888 };
	dma2d.LayerCfg[1] = (DMA2D_LayerCfgTypeDef){ .InputColorMode = DMA2D_INPUT_ARGB8888 };
	if (HAL_DMA2D_Init(&dma2d) != HAL_OK || HAL_DMA2D_ConfigLayer(&dma2d, 1) != HAL_OK) {
		return -1;
	}
	dma2d.XferCpltCallback = on_complete;
	dma2d.XferErrorCallback = on_error;
	HAL_IRQ(DMA2D_IRQn, HAL_DMA2D_IRQHandler, &dma2d);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return HAL_RCC_GetHCLKFreq() == hz ? 0 : -1;
}
