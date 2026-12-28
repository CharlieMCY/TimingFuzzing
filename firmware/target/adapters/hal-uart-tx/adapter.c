/* Adapter of the UART driver of ST's HAL for sending by DMA: USART3 with its
 * transmit line on PB10, DMA1 channel 2 with request 2.
 *
 * HAL_UART_Transmit_DMA is HAL_UART_Transmit_DMA(&huart3, data, size),
 * HAL_UART_AbortTransmit_IT is HAL_UART_AbortTransmit_IT(&huart3), and
 * HAL_UART_GetState is HAL_UART_GetState(&huart3). The number of each call is
 * the value that it returns, as it is: a HAL_StatusTypeDef for the first two,
 * a HAL_UART_StateTypeDef for the third.
 *
 * "HAL_UART_TxCpltCallback" stands for HAL_UART_TxCpltCallback(),
 * "HAL_UART_ErrorCallback" for HAL_UART_ErrorCallback() and
 * "HAL_UART_AbortTransmitCpltCallback" for HAL_UART_AbortTransmitCpltCallback().
 * Each of them gets only the handle: the note has no buffer and the amount -1.
 *
 * Every call is made in every place: the documentation forbids none of them at
 * any moment or in any place, and says of none that it can block.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_tx_cplt[] = "HAL_UART_TxCpltCallback";
static const char note_error[] = "HAL_UART_ErrorCallback";
static const char note_abort_transmit_cplt[] = "HAL_UART_AbortTransmitCpltCallback";

static DMA_HandleTypeDef hdma_usart3_tx = {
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

static UART_HandleTypeDef huart3 = {
	.Instance = USART3,
	.Init = {
		.BaudRate = 115200,
		.WordLength = UART_WORDLENGTH_8B,
		.StopBits = UART_STOPBITS_1,
		.Parity = UART_PARITY_NONE,
		.Mode = UART_MODE_TX,
		.HwFlowCtl = UART_HWCONTROL_NONE,
		.OverSampling = UART_OVERSAMPLING_16,
		.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE,
	},
	.AdvancedInit = {
		.AdvFeatureInit = UART_ADVFEATURE_NO_INIT,
	},
};

void USART3_IRQHandler(void)
{
	HAL_UART_IRQHandler(&huart3);
}

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&hdma_usart3_tx);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
	core_note(note_tx_cplt, NULL, -1);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
	core_note(note_error, NULL, -1);
}

void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *huart)
{
	core_note(note_abort_transmit_cplt, NULL, -1);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_UART_Transmit_DMA(&huart3, data, (uint16_t)size);
}

static int32_t abort_transmit_it(uint8_t *data, uint32_t size)
{
	return HAL_UART_AbortTransmit_IT(&huart3);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return (int32_t)HAL_UART_GetState(&huart3);
}

const adapter_call adapter_calls[] = {
	transmit_dma,
	abort_transmit_it,
	get_state,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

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

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	__HAL_RCC_USART3_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &tx);
	if (HAL_DMA_Init(&hdma_usart3_tx) != HAL_OK)
		return -1;
	__HAL_LINKDMA(&huart3, hdmatx, hdma_usart3_tx);
	HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
	HAL_NVIC_SetPriority(USART3_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(USART3_IRQn);
	return HAL_UART_Init(&huart3) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	huart3.Init.BaudRate = hz;
	return HAL_UART_Init(&huart3) == HAL_OK ? 0 : -1;
}
