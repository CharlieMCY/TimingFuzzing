/* STM32Cube HAL, DMA: 0 HAL_DMA_Start_IT, 1 HAL_DMA_Abort_IT, 2 HAL_DMA_GetState. Device:
 * DMA1 channel 1 with request 0, memory to memory. C is XferCpltCallback, A is
 * XferAbortCallback, E is XferErrorCallback of the handle; none of them names a request
 * or an amount. Each call returns the return value of the driver: 0 and 1 a
 * HAL_StatusTypeDef, 2 a HAL_DMA_StateTypeDef.
 *
 * Every call is made: the documentation forbids none of them at any moment or in any
 * place.
 *
 * The words of a request go to GPIOB->BSRR, so PB10 goes up and down once for each data
 * unit. Their values are the same in every request, so `data` only names the request.
 */
#include "../hal.h"

#define UNIT_WORDS 64u /* words in a data unit */

/* Not set up with hal_dma(): it turns MemInc on, and here the destination is one register. */
static DMA_HandleTypeDef dma = {
	.Instance = DMA1_Channel1,
	.Init = {
		.Request = DMA_REQUEST_0,
		.Direction = DMA_MEMORY_TO_MEMORY,
		.PeriphInc = DMA_PINC_ENABLE, /* the source: words */
		.MemInc = DMA_MINC_DISABLE, /* the destination: GPIOB->BSRR */
		.PeriphDataAlignment = DMA_PDATAALIGN_WORD,
		.MemDataAlignment = DMA_MDATAALIGN_WORD,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_HIGH,
	},
};

/* What every request hands to the driver, enough for the longest one. adapter_init fills
 * it, and nothing changes it afterwards.
 */
static uint32_t words[ADAPTER_SIZE_MAX][UNIT_WORDS];

static HAL_NOTE('C', on_complete, DMA_HandleTypeDef)
static HAL_NOTE('A', on_abort, DMA_HandleTypeDef)
static HAL_NOTE('E', on_error, DMA_HandleTypeDef)

static int32_t start(uint8_t *data, uint32_t size)
{
	return HAL_DMA_Start_IT(&dma, (uint32_t)words, (uint32_t)&GPIOB->BSRR,
				size * UNIT_WORDS);
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	return HAL_DMA_Abort_IT(&dma);
}

static int32_t state(uint8_t *data, uint32_t size)
{
	return HAL_DMA_GetState(&dma);
}

const adapter_call adapter_calls[] = { start, stop, state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

int adapter_init(void)
{
	for (uint32_t unit = 0u; unit < ADAPTER_SIZE_MAX; unit++) {
		words[unit][0] = GPIO_BSRR_BS10;
		words[unit][UNIT_WORDS / 2u] = GPIO_BSRR_BR10; /* the 33rd word */
	}

	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, 0u);

	__HAL_RCC_DMA1_CLK_ENABLE();
	if (HAL_DMA_Init(&dma) != HAL_OK ||
	    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_CPLT_CB_ID, on_complete) != HAL_OK ||
	    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_ABORT_CB_ID, on_abort) != HAL_OK ||
	    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_ERROR_CB_ID, on_error) != HAL_OK) {
		return -1;
	}
	HAL_IRQ(DMA1_Channel1_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == HAL_RCC_GetHCLKFreq() ? 0 : -1;
}
