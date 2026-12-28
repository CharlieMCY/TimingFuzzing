/* Adapter of the DMA driver of ST's HAL, stm32l4xx_hal_dma.c, on DMA1
 * channel 1: a transfer from memory to memory in words of 32 bits, from
 * `words` to GPIOB->BSRR, whose address stays the same. A data unit is 64
 * words: the first is GPIO_BSRR_BS10, the 33rd GPIO_BSRR_BR10, the others 0.
 * PB10 is a push-pull output, low before the first request.
 *
 * Calls, each of which passes on the value that its function returns:
 *   HAL_DMA_Start_IT  HAL_DMA_Start_IT(&dma, words, &GPIOB->BSRR, 64 * size),
 *                     a HAL_StatusTypeDef
 *   HAL_DMA_Abort_IT  HAL_DMA_Abort_IT(&dma), a HAL_StatusTypeDef
 *   HAL_DMA_GetState  HAL_DMA_GetState(&dma), a HAL_DMA_StateTypeDef
 *
 * Notifications, each passed on with the buffer 0 and the number -1:
 *   XferCpltCallback   the callback registered for HAL_DMA_XFER_CPLT_CB_ID
 *   XferErrorCallback  the callback registered for HAL_DMA_XFER_ERROR_CB_ID
 *   XferAbortCallback  the callback registered for HAL_DMA_XFER_ABORT_CB_ID
 *
 * Every call is made in every place: the documentation forbids none of them
 * at any moment or in any place, and says of none that it can block.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_cplt[] = "XferCpltCallback";
static const char note_error[] = "XferErrorCallback";
static const char note_abort[] = "XferAbortCallback";

#define UNIT_WORDS 64u

static uint32_t words[ADAPTER_SIZE_MAX * UNIT_WORDS];

static DMA_HandleTypeDef dma = {
	.Instance = DMA1_Channel1,
	.Init = {
		.Request = DMA_REQUEST_0,
		.Direction = DMA_MEMORY_TO_MEMORY,
		.PeriphInc = DMA_PINC_ENABLE,
		.MemInc = DMA_MINC_DISABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_WORD,
		.MemDataAlignment = DMA_MDATAALIGN_WORD,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_LOW,
	},
};

static void on_cplt(DMA_HandleTypeDef *hdma)
{
	core_note(note_cplt, NULL, -1);
}

static void on_error(DMA_HandleTypeDef *hdma)
{
	core_note(note_error, NULL, -1);
}

static void on_abort(DMA_HandleTypeDef *hdma)
{
	core_note(note_abort, NULL, -1);
}

void DMA1_Channel1_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma);
}

static int32_t start_it(uint8_t *data, uint32_t size)
{
	return HAL_DMA_Start_IT(&dma, (uint32_t)words, (uint32_t)&GPIOB->BSRR,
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
const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	GPIO_InitTypeDef pin = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_OUTPUT_PP,
		.Pull = GPIO_NOPULL,
		.Speed = GPIO_SPEED_FREQ_LOW,
	};
	uint32_t unit;

	for (unit = 0; unit < ADAPTER_SIZE_MAX; unit++) {
		words[unit * UNIT_WORDS] = GPIO_BSRR_BS10;
		words[unit * UNIT_WORDS + 32] = GPIO_BSRR_BR10;
	}

	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
	HAL_GPIO_Init(GPIOB, &pin);

	__HAL_RCC_DMA1_CLK_ENABLE();
	if (HAL_DMA_Init(&dma))
		return -1;
	if (HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_CPLT_CB_ID, on_cplt))
		return -1;
	if (HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_ERROR_CB_ID, on_error))
		return -1;
	if (HAL_DMA_RegisterCallback(&dma, HAL_DMA_XFER_ABORT_CB_ID, on_abort))
		return -1;
	HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == HAL_RCC_GetHCLKFreq() ? 0 : -1;
}
