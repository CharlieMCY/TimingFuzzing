/* Adapter of ST's HAL DMA driver, stm32l4xx_hal_dma.c, on DMA1 channel 1: a
 * transfer from memory to memory in words of 32 bits, from units[] to the
 * register GPIOB->BSRR. A data unit is a row of units[], 64 words: the first
 * GPIO_BSRR_BS10, the 33rd GPIO_BSRR_BR10, the others 0. The value of the
 * data of a request is not used.
 *
 * Calls, each returning the number of the value that the driver returns:
 *	HAL_DMA_Start_IT	HAL_DMA_Start_IT(&dma, units, &GPIOB->BSRR,
 *				64 * size), a HAL_StatusTypeDef: HAL_OK 0,
 *				HAL_ERROR 1, HAL_BUSY 2, HAL_TIMEOUT 3
 *	HAL_DMA_Abort_IT	HAL_DMA_Abort_IT(&dma), a HAL_StatusTypeDef
 *	HAL_DMA_GetState	HAL_DMA_GetState(&dma), a HAL_DMA_StateTypeDef:
 *				HAL_DMA_STATE_RESET 0, HAL_DMA_STATE_READY 1,
 *				HAL_DMA_STATE_BUSY 2, HAL_DMA_STATE_TIMEOUT 3
 *
 * Notifications, from the callbacks set with HAL_DMA_RegisterCallback(); a
 * callback gets only the handle of the channel, so each goes to core_note()
 * with the buffer 0 and the amount -1:
 *	XferCpltCallback	the callback of HAL_DMA_XFER_CPLT_CB_ID
 *	XferErrorCallback	the callback of HAL_DMA_XFER_ERROR_CB_ID
 *	XferAbortCallback	the callback of HAL_DMA_XFER_ABORT_CB_ID
 *
 * Calls not made: none. The documentation forbids none of the three calls at
 * a moment or in a place, and names no other function for a call in a
 * callback or with interrupts masked.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char name_cplt[] = "XferCpltCallback";
static const char name_error[] = "XferErrorCallback";
static const char name_abort[] = "XferAbortCallback";

#define UNIT_WORDS 64u

static DMA_HandleTypeDef dma;
static uint32_t units[ADAPTER_SIZE_MAX][UNIT_WORDS];

static void xfer_cplt(DMA_HandleTypeDef *hdma)
{
	core_note(name_cplt, 0, -1);
}

static void xfer_error(DMA_HandleTypeDef *hdma)
{
	core_note(name_error, 0, -1);
}

static void xfer_abort(DMA_HandleTypeDef *hdma)
{
	core_note(name_abort, 0, -1);
}

void DMA1_Channel1_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma);
}

static int32_t start_it(uint8_t *data, uint32_t size)
{
	return HAL_DMA_Start_IT(&dma, (uint32_t)units, (uint32_t)&GPIOB->BSRR,
				size * UNIT_WORDS);
}

static int32_t abort_it(uint8_t *data, uint32_t size)
{
	return HAL_DMA_Abort_IT(&dma);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_DMA_GetState(&dma);
}

const adapter_call adapter_calls[] = { start_it, abort_it, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	GPIO_InitTypeDef pin = { .Pin = GPIO_PIN_10, .Mode = GPIO_MODE_OUTPUT_PP,
				 .Pull = GPIO_NOPULL, .Speed = GPIO_SPEED_FREQ_LOW };
	unsigned i;

	for (i = 0; i < ADAPTER_SIZE_MAX; i++) {
		units[i][0] = GPIO_BSRR_BS10;
		units[i][UNIT_WORDS / 2] = GPIO_BSRR_BR10;
	}

	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
	HAL_GPIO_Init(GPIOB, &pin);

	__HAL_RCC_DMA1_CLK_ENABLE();
	dma.Instance = DMA1_Channel1;
	dma.Init.Request = DMA_REQUEST_0;
	dma.Init.Direction = DMA_MEMORY_TO_MEMORY;
	dma.Init.PeriphInc = DMA_PINC_ENABLE;	/* the source in memory-to-memory mode */
	dma.Init.MemInc = DMA_MINC_DISABLE;	/* the destination, GPIOB->BSRR */
	dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
	dma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
	dma.Init.Mode = DMA_NORMAL;
	dma.Init.Priority = DMA_PRIORITY_LOW;
	if (HAL_DMA_Init(&dma) != HAL_OK ||
	    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_CPLT_CB_ID, xfer_cplt) != HAL_OK ||
	    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_ERROR_CB_ID, xfer_error) != HAL_OK ||
	    HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_ABORT_CB_ID, xfer_abort) != HAL_OK)
		return -1;

	HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 1, 0);	/* below the tick of the HAL, at 0 */
	HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
	return 0;
}

/* DMA1 runs at the rate of HCLK, which the adapter does not change */
int adapter_speed(uint32_t hz)
{
	return hz == HAL_RCC_GetHCLKFreq() ? 0 : -1;
}
