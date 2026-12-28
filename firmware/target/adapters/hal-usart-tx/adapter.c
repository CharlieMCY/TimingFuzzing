/* The adapter of ST's HAL USART driver: USART3 sends on PB10 by DMA1
 * channel 2.
 *
 * The calls, each on the handle of USART3:
 * - HAL_USART_Transmit_DMA: HAL_USART_Transmit_DMA() with the buffer itself
 *   and the size. The number is the HAL_StatusTypeDef that it returns.
 * - HAL_USART_Abort_IT: HAL_USART_Abort_IT(). The number is the
 *   HAL_StatusTypeDef that it returns.
 * - HAL_USART_GetState: HAL_USART_GetState(). The number is the
 *   HAL_USART_StateTypeDef that it returns.
 *
 * The notifications HAL_USART_TxCpltCallback, HAL_USART_ErrorCallback and
 * HAL_USART_AbortCpltCallback are the callbacks of these names. They get
 * only the handle, and the start returns only its status: each passes NULL
 * for the buffer and -1 for the amount.
 *
 * Every call is made in every place: the documentation forbids none of them
 * anywhere and says of none of them that it can block.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char NOTE_TX_CPLT[] = "HAL_USART_TxCpltCallback";
static const char NOTE_ERROR[] = "HAL_USART_ErrorCallback";
static const char NOTE_ABORT_CPLT[] = "HAL_USART_AbortCpltCallback";

static DMA_HandleTypeDef dma_tx = {
	.Instance = DMA1_Channel2,
	.Init = {
		.Request = DMA_REQUEST_2,
		.Direction = DMA_MEMORY_TO_PERIPH,
		.PeriphInc = DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		.MemDataAlignment = DMA_MDATAALIGN_BYTE,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_LOW,
	},
};

static USART_HandleTypeDef usart3 = {
	.Instance = USART3,
	.Init = {
		.BaudRate = 115200,
		.WordLength = USART_WORDLENGTH_8B,
		.StopBits = USART_STOPBITS_1,
		.Parity = USART_PARITY_NONE,
		.Mode = USART_MODE_TX,
		.CLKPolarity = USART_POLARITY_LOW,
		.CLKPhase = USART_PHASE_1EDGE,
		.CLKLastBit = USART_LASTBIT_DISABLE,
	},
};

void HAL_USART_TxCpltCallback(USART_HandleTypeDef *husart)
{
	core_note(NOTE_TX_CPLT, NULL, -1);
}

void HAL_USART_ErrorCallback(USART_HandleTypeDef *husart)
{
	core_note(NOTE_ERROR, NULL, -1);
}

void HAL_USART_AbortCpltCallback(USART_HandleTypeDef *husart)
{
	core_note(NOTE_ABORT_CPLT, NULL, -1);
}

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_tx);
}

void USART3_IRQHandler(void)
{
	HAL_USART_IRQHandler(&usart3);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_USART_Transmit_DMA(&usart3, data, (uint16_t)size);
}

static int32_t abort_it(uint8_t *data, uint32_t size)
{
	return HAL_USART_Abort_IT(&usart3);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_USART_GetState(&usart3);
}

const adapter_call adapter_calls[] = {
	transmit_dma,
	abort_it,
	get_state,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	GPIO_InitTypeDef tx = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLUP,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF7_USART3,
	};

	__HAL_RCC_USART3_CONFIG(RCC_USART3CLKSOURCE_PCLK1);
	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &tx);
	if (HAL_DMA_Init(&dma_tx) != HAL_OK)
		return -1;
	__HAL_LINKDMA(&usart3, hdmatx, dma_tx);
	HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
	HAL_NVIC_SetPriority(USART3_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(USART3_IRQn);
	return HAL_USART_Init(&usart3) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	usart3.Init.BaudRate = hz;
	return HAL_USART_Init(&usart3) == HAL_OK ? 0 : -1;
}
