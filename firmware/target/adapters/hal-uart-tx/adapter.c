/* Adapter of the UART driver of ST's HAL, stm32l4xx_hal_uart.c: USART3 sends
 * on PB10 by DMA, DMA1 channel 2 with request 2.
 *
 * The calls, in the order of the contract:
 *   HAL_UART_Transmit_DMA      HAL_UART_Transmit_DMA(&uart, data, size): the
 *                              buffer itself, size bytes
 *   HAL_UART_AbortTransmit_IT  HAL_UART_AbortTransmit_IT(&uart)
 *   HAL_UART_GetState          HAL_UART_GetState(&uart)
 * The first two return a status code, HAL_StatusTypeDef, the third the state
 * code of the handle, HAL_UART_StateTypeDef; each is passed on as it is.
 *
 * The notifications, each the call of the callback of its name:
 *   "HAL_UART_TxCpltCallback"             HAL_UART_TxCpltCallback()
 *   "HAL_UART_ErrorCallback"              HAL_UART_ErrorCallback()
 *   "HAL_UART_AbortTransmitCpltCallback"  HAL_UART_AbortTransmitCpltCallback()
 * Each callback gets only the handle of the UART, which names no request and
 * reports no number: core_note() gets NULL and -1.
 *
 * Every call is made: no sentence of the documentation forbids one of them at
 * a moment or in a place.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_tx_cplt[] = "HAL_UART_TxCpltCallback";
static const char note_error[] = "HAL_UART_ErrorCallback";
static const char note_abort_transmit_cplt[] = "HAL_UART_AbortTransmitCpltCallback";

static DMA_HandleTypeDef dma = {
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

static UART_HandleTypeDef uart = {
	.Instance = USART3,
	.Init = {
		.BaudRate = 115200, /* until the first adapter_speed() */
		.WordLength = UART_WORDLENGTH_8B,
		.StopBits = UART_STOPBITS_1,
		.Parity = UART_PARITY_NONE,
		.Mode = UART_MODE_TX,
		.HwFlowCtl = UART_HWCONTROL_NONE,
		.OverSampling = UART_OVERSAMPLING_16,
	},
};

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma);
}

void USART3_IRQHandler(void)
{
	HAL_UART_IRQHandler(&uart);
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
	return HAL_UART_Transmit_DMA(&uart, data, size);
}

static int32_t abort_transmit_it(uint8_t *data, uint32_t size)
{
	return HAL_UART_AbortTransmit_IT(&uart);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_UART_GetState(&uart);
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
		.Pull = GPIO_PULLUP, /* the line rests high */
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF7_USART3,
	};

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	__HAL_RCC_USART3_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &tx);
	if (HAL_DMA_Init(&dma) != HAL_OK)
		return -1;
	__HAL_LINKDMA(&uart, hdmatx, dma);
	/* below the tick of the HAL, which board.c gives priority 0 */
	HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
	HAL_NVIC_SetPriority(USART3_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(USART3_IRQn);
	return HAL_UART_Init(&uart) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	uart.Init.BaudRate = hz;
	return HAL_UART_Init(&uart) == HAL_OK ? 0 : -1;
}
